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

#include "cyber/statistics/statistics.h"
#include "cyber/time/time.h"
#include "cyber/transport/common/endpoint.h"
#include "cyber/transport/dispatcher/rtps_dispatcher.h"

namespace apollo {
namespace cyber {
namespace transport {

RtpsDispatcher::RtpsDispatcher() : participant_(nullptr) {}

RtpsDispatcher::~RtpsDispatcher() { Shutdown(); }

RtpsSubListenerAdapter::RtpsSubListenerAdapter(uint64_t channel_id,
                                               NewMsgCallback callback)
    : channel_id_(channel_id), callback_(std::move(callback)) {}

void RtpsSubListenerAdapter::OnMessage(const std::string& payload,
                                       const dds::DdsMessageInfo& info) {
  MessageInfo msg_info;
  Identity sender_id(false);
  sender_id.set_data(info.sender_id.data());
  msg_info.set_sender_id(sender_id);

  Identity spare_id(false);
  spare_id.set_data(info.spare_id.data());
  msg_info.set_spare_id(spare_id);

  msg_info.set_seq_num(info.seq_num);
  msg_info.set_msg_seq_num(info.seq);

  uint64_t recv_time = Time::Now().ToNanosecond();
  uint64_t base_time = recv_time & 0xfffffff0000000;
  msg_info.set_send_time(base_time | static_cast<uint64_t>(info.timestamp));

  callback_(channel_id_, std::make_shared<std::string>(payload), msg_info);
}

void RtpsDispatcher::Shutdown() {
  if (is_shutdown_.exchange(true)) {
    return;
  }

  {
    std::lock_guard<std::mutex> lock(subs_mutex_);
    for (auto& item : subs_) {
      item.second.sub = nullptr;
    }
  }

  participant_ = nullptr;
}

void RtpsDispatcher::AddSubscriber(const RoleAttributes& self_attr) {
  if (participant_ == nullptr) {
    AWARN << "please set participant firstly.";
    return;
  }

  uint64_t channel_id = self_attr.channel_id();
  std::lock_guard<std::mutex> lock(subs_mutex_);
  if (subs_.count(channel_id) > 0) {
    return;
  }

  Subscriber new_sub;
  auto& qos = self_attr.qos_profile();

  auto listener_adapter = [this, self_attr](uint64_t channel_id,
                                const std::shared_ptr<std::string>& msg_str,
                                const MessageInfo& msg_info) {
    statistics::Statistics::Instance()->AddRecvCount(
      self_attr, msg_info.msg_seq_num());
    statistics::Statistics::Instance()->SetTotalMsgsStatus(
                              self_attr, msg_info.msg_seq_num());
    this->OnMessage(channel_id, msg_str, msg_info);
  };

  new_sub.sub_listener = std::make_shared<RtpsSubListenerAdapter>(
      channel_id, listener_adapter);

  new_sub.sub = participant_->CreateSubscriber(
      self_attr.channel_name(), qos, new_sub.sub_listener.get());
  RETURN_IF_NULL(new_sub.sub);
  subs_[channel_id] = new_sub;
}

void RtpsDispatcher::OnMessage(uint64_t channel_id,
                               const std::shared_ptr<std::string>& msg_str,
                               const MessageInfo& msg_info) {
  if (is_shutdown_.load()) {
    return;
  }

  ListenerHandlerBasePtr* handler_base = nullptr;
  if (msg_listeners_.Get(channel_id, &handler_base)) {
    auto handler =
        std::dynamic_pointer_cast<ListenerHandler<std::string>>(*handler_base);
    handler->Run(msg_str, msg_info);
  }
}

}  // namespace transport
}  // namespace cyber
}  // namespace apollo
