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

#ifndef CYBER_LOGGER_BACKEND_BUILTIN_BUILTIN_BACKEND_H_
#define CYBER_LOGGER_BACKEND_BUILTIN_BUILTIN_BACKEND_H_

#include <memory>
#include <thread>

#include "cyber/logger/backend/builtin/async_logger.h"
#include "cyber/logger/log_sink.h"

namespace apollo {
namespace cyber {
namespace logger {
namespace internal {

// Default CyberRT file backend: AsyncLogger + LogFileObject writing per-module
// files with the configurable line-header template.
class BuiltinLogBackend : public LogBackend {
 public:
  BuiltinLogBackend() : logger_(new AsyncLogger()) {}

  void Start() override { logger_->Start(); }

  void WriteRecord(const LogRecord& record) override {
    logger_->WriteRecord(record.level, record.timestamp, record.usec,
                         record.tid, record.file, record.line, record.message);
  }

  void Flush() override { logger_->Flush(); }

  void Stop() override { logger_->Stop(); }

  std::thread* LogThread() override { return logger_->LogThread(); }

 private:
  std::unique_ptr<AsyncLogger> logger_;
};

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_LOGGER_BACKEND_BUILTIN_BUILTIN_BACKEND_H_
