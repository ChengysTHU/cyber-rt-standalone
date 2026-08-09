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

#include "cyber/logger/log_message.h"

#include "glog/logging.h"

namespace apollo {
namespace cyber {
namespace logger {

namespace {

google::LogSeverity ToGlogSeverity(LogLevel level) {
  switch (level) {
    case LogLevel::DEBUG:
    case LogLevel::INFO:
      return google::INFO;
    case LogLevel::WARN:
      return google::WARNING;
    case LogLevel::ERROR:
      return google::ERROR;
    case LogLevel::FATAL:
      return google::FATAL;
  }
  return google::INFO;
}

}  // namespace

LogMessage::LogMessage(LogLevel level, const char* file, int line)
    : level_(level), file_(file), line_(line) {}

LogMessage::~LogMessage() {
  // Stage 1: hand the collected text to glog, which formats the line header
  // and writes through the installed base::Logger (AsyncLogger).  The output
  // is byte-identical to the pre-refactor macros.  Stage 2 replaces this
  // delegation with delivery through the CyberRT LogSink registry.
  google::LogMessage glog_message(file_, line_, ToGlogSeverity(level_));
  glog_message.stream() << stream_.str();
}

bool VLogEnabled(int level) { return FLAGS_v >= level; }

}  // namespace logger
}  // namespace cyber
}  // namespace apollo
