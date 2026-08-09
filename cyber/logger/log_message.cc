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

#include <sys/syscall.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "cyber/logger/log_sink.h"

namespace apollo {
namespace cyber {
namespace logger {

namespace {

uint32_t GetTid() {
  return static_cast<uint32_t>(syscall(SYS_gettid));
}

const char* BaseName(const char* file) {
  const char* slash = strrchr(file, '/');
  return slash != nullptr ? slash + 1 : file;
}

}  // namespace

LogMessage::LogMessage(LogLevel level, const char* file, int line)
    : level_(level), file_(file), line_(line) {}

LogMessage::~LogMessage() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);

  // glog semantics: messages below FLAGS_minloglevel are dropped, but a
  // FATAL message still terminates the process.
  if (LogLevelNumber(level_) < GetLoggerSettings().min_log_level) {
    if (level_ == LogLevel::FATAL) {
      internal::LogSinkRegistry::Instance().Flush();
      std::abort();
    }
    return;
  }

  const uint32_t tid = GetTid();
  const char* base = BaseName(file_);
  std::string content = stream_.str();
  internal::LogSinkRegistry::Instance().Write(level_, tv.tv_sec, tv.tv_usec,
                                              tid, base, line_,
                                              std::move(content));

  if (level_ == LogLevel::FATAL) {
    internal::LogSinkRegistry::Instance().Flush();
    // Print the formatted fatal line to stderr, then abort.  glog additionally
    // dumps a stack trace here; that part is a documented known difference.
    std::string line = FormatLogLine(level_, tv.tv_sec, tv.tv_usec, tid, base,
                                     line_, stream_.str(),
                                     GetLogLineFormat());
    fwrite(line.data(), 1, line.size(), stderr);
    std::abort();
  }
}

// Stage 3: CyberRT-owned verbose level (default 0, matching old glog FLAGS_v
// default; enable debug output with logger::SetVerboseLevel(4)).
bool VLogEnabled(int level) { return GetVerboseLevel() >= level; }

}  // namespace logger
}  // namespace cyber
}  // namespace apollo
