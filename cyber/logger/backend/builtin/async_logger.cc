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

#include "cyber/logger/backend/builtin/async_logger.h"

#include <cstdlib>
#include <string>
#include <thread>
#include <unordered_map>

#include "cyber/base/macros.h"
#include "cyber/common/log.h"
#include "cyber/logger/backend/builtin/logger_util.h"

namespace apollo {
namespace cyber {
namespace logger {

AsyncLogger::AsyncLogger() {
  active_buf_.reset(new std::deque<Msg>());
  flushing_buf_.reset(new std::deque<Msg>());
}

AsyncLogger::~AsyncLogger() { Stop(); }

void AsyncLogger::Start() {
  ACHECK(state_.load(std::memory_order_acquire) == INITTED);
  state_.store(RUNNING, std::memory_order_release);
  log_thread_ = std::thread(&AsyncLogger::RunThread, this);
}

void AsyncLogger::Stop() {
  state_.store(STOPPED, std::memory_order_release);
  if (log_thread_.joinable()) {
    log_thread_.join();
  }

  FlushBuffer(active_buf_);
  ACHECK(active_buf_->empty());
  ACHECK(flushing_buf_->empty());
}

void AsyncLogger::WriteRecord(LogLevel level, time_t timestamp, int32_t usec,
                              uint32_t tid, const char* file, int line,
                              const std::string& message) {
  if (cyber_unlikely(state_.load(std::memory_order_acquire) != RUNNING)) {
    return;
  }
  if (message.empty()) {
    return;
  }
  while (flag_.test_and_set(std::memory_order_acquire)) {
    cpu_relax();
  }
  active_buf_->emplace_back(Msg{timestamp, usec, tid, file, line, level,
                                message});
  flag_.clear(std::memory_order_release);
}

void AsyncLogger::Flush() {
  std::lock_guard<std::mutex> lock(map_mutex_);
  for (auto& module_logger : module_logger_map_) {
    module_logger.second->Flush();
  }
}

uint32_t AsyncLogger::LogSize() {
  std::lock_guard<std::mutex> lock(map_mutex_);
  uint32_t total = 0;
  for (auto& module_logger : module_logger_map_) {
    total += module_logger.second->LogSize();
  }
  return total;
}

void AsyncLogger::RunThread() {
  while (state_ == RUNNING) {
    while (flag_.test_and_set(std::memory_order_acquire)) {
      cpu_relax();
    }
    active_buf_.swap(flushing_buf_);
    flag_.clear(std::memory_order_release);
    FlushBuffer(flushing_buf_);
    if (active_buf_->size() < 800) {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
}

void AsyncLogger::FlushBuffer(const std::unique_ptr<std::deque<Msg>>& buffer) {
  std::string module_name = "";
  const LoggerSettings settings = GetLoggerSettings();
  const std::string line_format = GetLogLineFormat();
  std::lock_guard<std::mutex> lock(map_mutex_);
  while (!buffer->empty()) {
    auto& msg = buffer->front();
    FindModuleName(&(msg.message), &module_name);

    if (module_logger_map_.find(module_name) == module_logger_map_.end()) {
      std::string file_name = module_name + ".log.INFO.";
      if (!settings.log_dir.empty()) {
        file_name = settings.log_dir + "/" + file_name;
      }
      module_logger_map_[module_name].reset(
          new LogFileObject(LogLevel::INFO, file_name.c_str()));
      module_logger_map_[module_name]->SetSymlinkBasename(module_name.c_str());
    }
    const bool force_flush = msg.level == LogLevel::WARN ||
                             msg.level == LogLevel::ERROR ||
                             msg.level == LogLevel::FATAL;
    std::string line = FormatLogLine(msg.level, msg.ts, msg.usec, msg.tid,
                                     msg.file, msg.line, msg.message,
                                     line_format);
    module_logger_map_.find(module_name)
        ->second->Write(force_flush, msg.ts, line.data(),
                        static_cast<int>(line.size()));
    buffer->pop_front();
  }
  for (auto& module_logger : module_logger_map_) {
    module_logger.second->Flush();
  }
}

}  // namespace logger
}  // namespace cyber
}  // namespace apollo
