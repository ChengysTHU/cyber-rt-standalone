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

#ifndef CYBER_LOGGER_BACKEND_GLOG_GLOG_BACKEND_H_
#define CYBER_LOGGER_BACKEND_GLOG_GLOG_BACKEND_H_

#include <atomic>

#include "cyber/logger/log_sink.h"

namespace apollo {
namespace cyber {
namespace logger {
namespace internal {

// Optional glog backend: routes every CyberRT record through google::LogMessage
// so glog owns header formatting, file destinations, stderr output and flag
// configuration (--log_dir, --minloglevel, ...).  FATAL is handled inside glog
// (flush + stderr + stack trace + abort), preserving the legacy behavior.
class GlogLogBackend : public LogBackend {
 public:
  void Start() override {}

  void WriteRecord(const LogRecord& record) override;

  void Flush() override;
  void Stop() override {}

 private:
  // One-time propagation of LoggerSettings.log_dir into glog's FLAGS_log_dir
  // (glog reads it when the first destination file is created).
  std::atomic<bool> log_dir_applied_{false};
};

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_LOGGER_BACKEND_GLOG_GLOG_BACKEND_H_
