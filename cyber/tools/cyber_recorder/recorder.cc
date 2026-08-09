/******************************************************************************
 * Copyright 2018 The Apollo Authors. All Rights Reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *****************************************************************************/

#include "cyber/tools/cyber_recorder/recorder.h"

#include <algorithm>
#include <iomanip>

#include "cyber/record/header_builder.h"

namespace apollo {
namespace cyber {
namespace record {

Recorder::Recorder(const std::string& output, bool all_channels,
                   const std::vector<std::string>& white_channels,
                   const std::vector<std::string>& black_channels,
                   bool allow_raw)
    : output_(output),
      all_channels_(all_channels),
      white_channels_(white_channels),
      black_channels_(black_channels),
      allow_raw_(allow_raw) {
  header_ = HeaderBuilder::GetHeader();
}

Recorder::Recorder(const std::string& output, bool all_channels,
                   const std::vector<std::string>& white_channels,
                   const std::vector<std::string>& black_channels,
                   const proto::Header& header, bool allow_raw)
    : output_(output),
      all_channels_(all_channels),
      white_channels_(white_channels),
      black_channels_(black_channels),
      header_(header),
      allow_raw_(allow_raw) {}

Recorder::~Recorder() { Stop(); }

bool Recorder::Start() {
  for (const auto& channel_name : white_channels_) {
    if (std::find(black_channels_.begin(), black_channels_.end(),
                  channel_name) != black_channels_.end()) {
      AERROR << "find channel in both of white list and black list, channel: "
             << channel_name;
      return false;
    }
  }

  auto get_patterns_func = [](const std::vector<std::string>& channels,
                              std::vector<std::regex>* channel_patterns) {
    for (const auto& channel_name : channels) {
      try {
        std::string name = "";
        /* replace escape character: \ to \\ */
        for (auto& c : channel_name) {
          if (c != '\\') {
            name += c;
          } else {
            name += "\\";
          }
        }
        channel_patterns->emplace_back(name);
      } catch (std::regex_error& e) {
        // ignored if channel name is not a regex string.
      }
    }
  };
  get_patterns_func(white_channels_, &white_channel_patterns_);
  get_patterns_func(black_channels_, &black_channel_patterns_);

  writer_.reset(new RecordWriter(header_));
  if (!writer_->Open(output_)) {
    AERROR << "Datafile open file error.";
    return false;
  }
  std::string node_name = "cyber_recorder_record_" + std::to_string(getpid());
  node_ = ::apollo::cyber::CreateNode(node_name);
  if (node_ == nullptr) {
    AERROR << "create node failed, node: " << node_name;
    return false;
  }
  if (!InitReadersImpl()) {
    AERROR << " _init_readers error.";
    return false;
  }
  message_count_ = 0;
  message_time_ = 0;
  message_dropped_ = 0;
  is_started_ = true;
  write_thread_.reset(new std::thread(&Recorder::WriteThreadFunc, this));
  display_thread_ =
      std::make_shared<std::thread>([this]() { this->ShowProgress(); });
  if (display_thread_ == nullptr) {
    AERROR << "init display thread error.";
    return false;
  }
  return true;
}

bool Recorder::Stop() {
  if (!is_started_ || is_stopping_) {
    return false;
  }
  is_stopping_ = true;
  // Drain the async queue first so every enqueued message lands in the file
  // before it is closed.
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    writer_stop_ = true;
  }
  queue_cv_.notify_all();
  if (write_thread_ && write_thread_->joinable()) {
    write_thread_->join();
    write_thread_ = nullptr;
  }
  if (!FreeReadersImpl()) {
    AERROR << " _free_readers error.";
    return false;
  }
  writer_->Close();
  node_.reset();
  if (display_thread_ && display_thread_->joinable()) {
    display_thread_->join();
    display_thread_ = nullptr;
  }
  is_started_ = false;
  is_stopping_ = false;
  return true;
}

void Recorder::TopologyCallback(const ChangeMsg& change_message) {
  ADEBUG << "ChangeMsg in Topology Callback:" << std::endl
         << change_message.ShortDebugString();
  if (change_message.role_type() != apollo::cyber::proto::ROLE_WRITER) {
    ADEBUG << "Change message role type is not ROLE_WRITER.";
    return;
  }
  FindNewChannel(change_message.role_attr());
}

void Recorder::FindNewChannel(const RoleAttributes& role_attr) {
  if (!role_attr.has_channel_name() || role_attr.channel_name().empty()) {
    AWARN << "change message not has a channel name or has an empty one.";
    return;
  }
  if (!role_attr.has_message_type() || role_attr.message_type().empty()) {
    AWARN << "Change message not has a message type or has an empty one.";
    return;
  }
  // Skip channels that already have a reader; this also keeps the raw
  // channel counter to unique channels (each writer join would otherwise
  // count again).
  if (channel_reader_map_.find(role_attr.channel_name()) !=
      channel_reader_map_.end()) {
    return;
  }
  if (!role_attr.has_proto_desc() || role_attr.proto_desc().empty()) {
    if (!allow_raw_) {
      AWARN << "Change message not has a proto desc or has an empty one. "
               "Use --allow-raw to record channels without a descriptor "
               "(RawMessage).";
      return;
    }
    AINFO << "Recording raw channel without proto desc: "
          << role_attr.channel_name();
    ++raw_channel_count_;
  }

  auto channel_match_func = [&role_attr](
                                const std::vector<std::string> channels,
                                std::vector<std::regex>& patterns) -> bool {
    if (std::find(channels.begin(), channels.end(), role_attr.channel_name()) !=
        channels.end()) {
      return true;
    }
    for (const auto& pattern : patterns) {
      if (std::regex_match(role_attr.channel_name(), pattern)) {
        return true;
      }
    }
    return false;
  };

  // white channel matching
  if (!all_channels_ &&
      !channel_match_func(white_channels_, white_channel_patterns_)) {
    ADEBUG << "New channel '" << role_attr.channel_name()
           << "' was found, but not in record list.";
    return;
  }
  // black channel matching
  if (channel_match_func(black_channels_, black_channel_patterns_)) {
    ADEBUG << "New channel '" << role_attr.channel_name()
           << "' was found, but it appears in the blacklist.";
    return;
  }

  if (!writer_->WriteChannel(role_attr.channel_name(), role_attr.message_type(),
                             role_attr.proto_desc())) {
    AERROR << "write channel fail, channel:" << role_attr.channel_name();
  }
  InitReaderImpl(role_attr.channel_name(), role_attr.message_type());
}

bool Recorder::InitReadersImpl() {
  std::shared_ptr<ChannelManager> channel_manager =
      TopologyManager::Instance()->channel_manager();

  // get historical writers
  std::vector<proto::RoleAttributes> role_attr_vec;
  channel_manager->GetWriters(&role_attr_vec);
  for (auto role_attr : role_attr_vec) {
    FindNewChannel(role_attr);
  }

  // listen new writers in future
  change_conn_ = channel_manager->AddChangeListener(
      std::bind(&Recorder::TopologyCallback, this, std::placeholders::_1));
  if (!change_conn_.IsConnected()) {
    AERROR << "change connection is not connected";
    return false;
  }
  return true;
}

bool Recorder::FreeReadersImpl() {
  std::shared_ptr<ChannelManager> channel_manager =
      TopologyManager::Instance()->channel_manager();

  channel_manager->RemoveChangeListener(change_conn_);

  return true;
}

bool Recorder::InitReaderImpl(const std::string& channel_name,
                              const std::string& message_type) {
  try {
    std::weak_ptr<Recorder> weak_this = shared_from_this();
    std::shared_ptr<ReaderBase> reader = nullptr;
    auto callback = [weak_this, channel_name](
                        const std::shared_ptr<RawMessage>& raw_message) {
      auto share_this = weak_this.lock();
      if (!share_this) {
        return;
      }
      share_this->ReaderCallback(raw_message, channel_name);
    };
    ReaderConfig config;
    config.channel_name = channel_name;
    // Apollo used gflags::Int32FromEnv here; keep the behavior without the
    // gflags dependency.
    config.pending_queue_size = 50;
    if (const char* v = std::getenv("CYBER_PENDING_QUEUE_SIZE")) {
      config.pending_queue_size = std::atoi(v);
    }
    reader = node_->CreateReader<RawMessage>(config, callback);
    if (reader == nullptr) {
      AERROR << "Create reader failed.";
      return false;
    }
    channel_reader_map_[channel_name] = reader;
    return true;
  } catch (const std::bad_weak_ptr& e) {
    AERROR << e.what();
    return false;
  }
}

void Recorder::ReaderCallback(const std::shared_ptr<RawMessage>& message,
                              const std::string& channel_name) {
  if (!is_started_ || is_stopping_) {
    AERROR << "record procedure is not started or stopping.";
    return;
  }

  if (message == nullptr) {
    AERROR << "message is nullptr, channel: " << channel_name;
    return;
  }

  message_time_ = Time::Now().ToNanosecond();
  PendingMessage pending;
  pending.channel_name = channel_name;
  pending.time = message_time_;
  pending.message = message;  // shared_ptr refcount only, no payload copy
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (message_queue_.size() >= kMaxQueueSize) {
      ++message_dropped_;
      return;
    }
    message_queue_.push_back(std::move(pending));
  }
  queue_cv_.notify_one();
  ++message_count_;
}

void Recorder::WriteThreadFunc() {
  while (true) {
    PendingMessage pending;
    {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      queue_cv_.wait(lock, [this] {
        return writer_stop_ || !message_queue_.empty();
      });
      if (message_queue_.empty()) {
        if (writer_stop_) {
          break;
        }
        continue;
      }
      pending = std::move(message_queue_.front());
      message_queue_.pop_front();
    }
    if (!writer_->WriteMessage(pending.channel_name, pending.message,
                               pending.time)) {
      AERROR << "write data fail, channel: " << pending.channel_name;
    }
  }
}

void Recorder::ShowProgress() {
  while (is_started_ && !is_stopping_) {
    std::cout << "\r[RUNNING]  Record Time: " << std::setprecision(3)
              << message_time_ / 1000000000
              << "    Progress: " << channel_reader_map_.size() << " channels, "
              << message_count_ << " messages";
    if (message_dropped_ > 0) {
      std::cout << " (" << message_dropped_ << " dropped)";
    }
    if (raw_channel_count_ > 0) {
      std::cout << " (" << raw_channel_count_ << " raw)";
    }
    std::cout.flush();
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
  }
  std::cout << std::endl;
}

}  // namespace record
}  // namespace cyber
}  // namespace apollo
