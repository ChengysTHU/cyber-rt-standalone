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

#ifndef CYBER_LOGGER_LOG_MESSAGE_H_
#define CYBER_LOGGER_LOG_MESSAGE_H_

#include <atomic>
#include <ostream>
#include <sstream>

namespace apollo {
namespace cyber {
namespace logger {

// Severity of a CyberRT log message.  This is the glog-independent level used
// by the macro layer (cyber/common/log.h) and, from stage 2 on, by the
// public LogSink interface.
enum class LogLevel { DEBUG, INFO, WARN, ERROR, FATAL };

// Streaming log message.  The macro layer creates one of these and streams
// the message content (including the [module] prefix) into stream(); the
// destructor hands the collected text to the active logger backend.
//
// Stage 1: the destructor delegates to glog (google::LogMessage), so the
// emitted line header and the write path stay byte-identical to the old
// macros.  Stage 2 replaces the delegation with delivery through the
// CyberRT LogSink registry.
class LogMessage {
 public:
  LogMessage(LogLevel level, const char* file, int line);
  ~LogMessage();

  LogMessage(const LogMessage&) = delete;
  LogMessage& operator=(const LogMessage&) = delete;

  std::ostream& stream() { return stream_; }

 private:
  LogLevel level_;
  const char* file_;
  int line_;
  std::ostringstream stream_;
};

// Lets LOG_IF-style macros expand to a void expression when the condition is
// false (see cyber/common/log.h).  Mirrors glog's LogMessageVoidify.
class LogMessageVoidify {
 public:
  LogMessageVoidify() {}
  void operator&(std::ostream&) {}
};

// ADEBUG (equivalent to the old VLOG(4)) is emitted when the verbose level is
// at least `level`.  Stage 1/2 read glog's FLAGS_v; stage 3 switches to a
// CyberRT-owned flag.
bool VLogEnabled(int level);

namespace internal {

// glog-compatible EVERY_N state: a message is logged when the mod-n counter
// wraps to 1, i.e. on the 1st, (n+1)th, (2n+1)th ... invocation.
class EveryNCounter {
 public:
  explicit EveryNCounter(int n) : n_(n) {}

  bool ShouldLog() {
    ++occurrences_;
    int mod = ++occurrences_mod_n_;
    if (mod > n_) {
      mod -= n_;
      occurrences_mod_n_ = mod;
    }
    return mod == 1;
  }

 private:
  int n_;
  std::atomic<int> occurrences_{0};
  std::atomic<int> occurrences_mod_n_{0};
};

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_LOGGER_LOG_MESSAGE_H_
