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

#ifndef CYBER_LOGGER_BACKEND_SPDLOG_SPDLOG_BACKEND_H_
#define CYBER_LOGGER_BACKEND_SPDLOG_SPDLOG_BACKEND_H_

#include <memory>
#include <mutex>

#include "cyber/logger/log_sink.h"

namespace spdlog {
class logger;
}

namespace apollo {
namespace cyber {
namespace logger {
namespace internal {

// Optional spdlog backend: writes the CyberRT-composed lines (configurable
// header template, default glog-identical) to a single rotating file
// <log_dir>/cyber.log using spdlog's thread-safe logger with a "%v" pattern.
class SpdlogLogBackend : public LogBackend {
 public:
  SpdlogLogBackend() = default;
  ~SpdlogLogBackend() override;

  void Start() override {}

  void WriteRecord(const LogRecord& record) override;

  void Flush() override;
  void Stop() override;

 private:
  std::shared_ptr<spdlog::logger> EnsureLogger();

  std::mutex mutex_;
  std::shared_ptr<spdlog::logger> logger_;
};

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_LOGGER_BACKEND_SPDLOG_SPDLOG_BACKEND_H_
