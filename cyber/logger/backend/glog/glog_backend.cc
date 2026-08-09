/******************************************************************************
 * Copyright 2026 The CyberRT Authors. All Rights Reserved.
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

#include "cyber/logger/backend/glog/glog_backend.h"

#include <string>

#include "glog/logging.h"

namespace apollo {
namespace cyber {
namespace logger {
namespace internal {

void GlogLogBackend::WriteRecord(const LogRecord& record) {
  if (!log_dir_applied_.load(std::memory_order_relaxed)) {
    const std::string& log_dir = GetLoggerSettings().log_dir;
    if (!log_dir.empty()) {
      google::SetCommandLineOption("log_dir", log_dir.c_str());
    }
    log_dir_applied_.store(true, std::memory_order_relaxed);
  }
  const google::LogSeverity severity =
      static_cast<google::LogSeverity>(LogLevelNumber(record.level));
  google::LogMessage glog_message(record.file, record.line, severity);
  glog_message.stream() << record.message;
}

void GlogLogBackend::Flush() { google::FlushLogFiles(google::GLOG_INFO); }

std::shared_ptr<LogBackend> CreateDefaultLogBackend(const char* binary_name) {
  google::InitGoogleLogging(binary_name != nullptr ? binary_name : "cyberrt");
  return std::make_shared<GlogLogBackend>();
}

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo
