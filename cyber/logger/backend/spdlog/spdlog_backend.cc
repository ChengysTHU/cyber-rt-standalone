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

#include "cyber/logger/backend/spdlog/spdlog_backend.h"

#include <string>

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/spdlog.h>

namespace apollo {
namespace cyber {
namespace logger {
namespace internal {

namespace {

constexpr const char* kLoggerName = "cyberrt";

}  // namespace

SpdlogLogBackend::~SpdlogLogBackend() { Stop(); }

std::shared_ptr<spdlog::logger> SpdlogLogBackend::EnsureLogger() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (logger_) {
    return logger_;
  }

  const LoggerSettings settings = GetLoggerSettings();
  std::string filename = settings.log_dir;
  if (!filename.empty() && filename.back() != '/') {
    filename += '/';
  }
  filename += "cyber.log";

  const size_t max_size_bytes =
      static_cast<size_t>(settings.max_log_size > 0 ? settings.max_log_size
                                                    : 1) *
      1024 * 1024;
  logger_ = spdlog::rotating_logger_mt(kLoggerName, filename, max_size_bytes,
                                       3);
  // "%v" = message only; the line (header + content) is already composed by
  // FormatLogLine, so spdlog must not add its own timestamp/level prefix.
  logger_->set_pattern("%v");
  return logger_;
}

void SpdlogLogBackend::WriteRecord(const LogRecord& record) {
  std::shared_ptr<spdlog::logger> logger = EnsureLogger();
  std::string formatted = FormatLogLine(record.level, record.timestamp,
                                        record.usec, record.tid, record.file,
                                        record.line, record.message,
                                        GetLogLineFormat());
  if (!formatted.empty() && formatted.back() == '\n') {
    formatted.pop_back();
  }
  logger->info(formatted);
}

void SpdlogLogBackend::Flush() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (logger_) {
    logger_->flush();
  }
}

void SpdlogLogBackend::Stop() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (logger_) {
    logger_->flush();
    spdlog::drop(kLoggerName);
    logger_.reset();
  }
}

std::shared_ptr<LogBackend> CreateDefaultLogBackend(const char* binary_name) {
  (void)binary_name;
  return std::make_shared<SpdlogLogBackend>();
}

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo
