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

#ifndef CYBER_LOGGER_LOG_SINK_H_
#define CYBER_LOGGER_LOG_SINK_H_

#include <atomic>
#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <thread>

#include <pthread.h>

#include "cyber/common/export.h"

namespace apollo {
namespace cyber {
namespace logger {

// Severity of a CyberRT log message.  This is the glog-independent level used
// by the macro layer (cyber/common/log.h), the public LogSink interface and
// the default file backend.
enum class LogLevel { DEBUG, INFO, WARN, ERROR, FATAL };

// Numeric level in glog's INFO=0..FATAL=3 ordering (DEBUG behaves like INFO).
inline int LogLevelNumber(LogLevel level) {
  switch (level) {
    case LogLevel::DEBUG:
      return 0;
    case LogLevel::INFO:
      return 0;
    case LogLevel::WARN:
      return 1;
    case LogLevel::ERROR:
      return 2;
    case LogLevel::FATAL:
      return 3;
  }
  return 0;
}

// Header character used by the default file backend (matches glog: DEBUG is
// emitted through the INFO channel).
inline char LogLevelChar(LogLevel level) {
  switch (level) {
    case LogLevel::DEBUG:
      return 'I';
    case LogLevel::INFO:
      return 'I';
    case LogLevel::WARN:
      return 'W';
    case LogLevel::ERROR:
      return 'E';
    case LogLevel::FATAL:
      return 'F';
  }
  return 'I';
}

// Settings migrated from the glog FLAGS_* knob set (stage 2 reads the glog
// values once at LoggingInit for behavior parity; stage 3 switches these to
// CyberRT-owned flags/config).
struct LoggerSettings {
  std::string log_dir;                       // was FLAGS_log_dir
  std::string log_link;                      // was FLAGS_log_link
  int min_log_level = 0;                     // was FLAGS_minloglevel (0=INFO)
  int max_log_size = 1800;                   // was FLAGS_max_log_size (MB)
  int log_buf_secs = 30;                     // was FLAGS_logbufsecs
  bool stop_logging_if_full_disk = false;    // was FLAGS_stop_logging_if_full_disk
  unsigned int logfile_mode = 0644;          // was FLAGS_logfile_mode
};

// Snapshot accessors: the registry keeps settings and the line format as
// immutable snapshots (shared_ptr<const T> swapped atomically), so reads are
// lock-free and remain safe even if a setter runs concurrently with logging.
CYBER_API LoggerSettings GetLoggerSettings();
CYBER_API void SetLoggerSettings(const LoggerSettings& settings);

// Verbose level backing ADEBUG (was glog FLAGS_v): ADEBUG is emitted when the
// verbose level is at least 4.  Default 0, matching the old suppressed state.
CYBER_API void SetVerboseLevel(int level);
CYBER_API int GetVerboseLevel();

// Full metadata of one log record.  `message` is the content including the
// "[module]" prefix, without a trailing newline.  Sinks that only override
// LogSink::Write() receive the content; sinks that need source location or
// sub-second timing override LogSink::WriteRecord(const LogRecord&).
struct LogRecord {
  LogLevel level;
  time_t timestamp;  // seconds since epoch
  int32_t usec;      // microseconds within the second
  uint32_t tid;      // thread id (gettid)
  const char* file;  // source file basename
  int line;          // source line
  std::string message;
};

// Public sink interface.  Every CyberRT log record (message content carries
// the "[module]" prefix) is delivered to an installed custom sink; the
// default file backend is selected by SetFileLogEnabled.  Custom sinks are
// invoked on the thread that produced the log message and receive the content
// without a formatted header, so they are free to apply their own layout.
class CYBER_API LogSink {
 public:
  virtual ~LogSink() = default;
  virtual void WriteRecord(const LogRecord& record) = 0;
  virtual void Flush() {}
};

// Install/query the custom sink.  Returns the previously installed sink.
CYBER_API std::shared_ptr<LogSink> SetLogSink(std::shared_ptr<LogSink> sink);
CYBER_API std::shared_ptr<LogSink> GetLogSink();

// Toggle the default file backend (AsyncLogger + LogFileObject).  When
// disabled no module log files are produced; a custom sink (if installed)
// remains the only consumer.
CYBER_API void SetFileLogEnabled(bool enabled);
CYBER_API bool FileLogEnabled();

// Line header template used by the default file backend.  Tokens:
//   %L %Y %m %d %H %M %S %f %t %F %n %%
// (see docs/logger_redesign.md section 6.3).  Default:
//   "%L%Y%m%d %H:%M:%S.%f %t %F:%n] "  (byte-identical to glog)
CYBER_API void SetLogLineFormat(const std::string& format);
CYBER_API std::string GetLogLineFormat();

// Compose one complete log line: formatted header + message + trailing '\n'.
CYBER_API std::string FormatLogLine(LogLevel level, time_t timestamp,
                                    int32_t usec, uint32_t tid,
                                    const char* file, int line,
                                    const std::string& message,
                                    const std::string& format);

// Built-in sinks.
class CYBER_API ConsoleLogSink : public LogSink {
 public:
  void WriteRecord(const LogRecord& record) override;
};

class CYBER_API NullLogSink : public LogSink {
 public:
  void WriteRecord(const LogRecord& record) override;
};

namespace internal {

// Default backend interface.  Each logger backend (builtin / glog / spdlog)
// is compiled as a separate source set selected by cmake/CyberRTLoggerBackend
// .cmake and implements this interface plus CreateDefaultLogBackend().
class LogBackend {
 public:
  virtual ~LogBackend() = default;
  virtual void Start() = 0;
  virtual void WriteRecord(const LogRecord& record) = 0;
  virtual void Flush() = 0;
  virtual void Stop() = 0;
  // Optional logging thread (builtin backend only; used for thread naming).
  virtual pthread_t LogThread() { return 0; }
};

// Provided by the selected logger backend (single definition per build).
std::shared_ptr<LogBackend> CreateDefaultLogBackend(const char* binary_name);

// Central dispatch point: LogMessage hands every record here; the registry
// forwards it to the default file backend and/or the installed custom sink.
//
// The registry itself is lock-free on the hot path (Write/Flush); sinks are
// responsible for their own thread safety (AsyncLogger double buffering,
// LogFileObject file lock).  Sink pointers are exchanged atomically, so
// install/remove is safe while producers are logging.  Settings and the line
// format are immutable snapshots swapped atomically, so concurrent setters
// and readers each observe a consistent value.
class LogSinkRegistry {
 public:
  LogSinkRegistry()
      : settings_(std::make_shared<const LoggerSettings>()),
        line_format_(
            std::make_shared<const std::string>("%L%Y%m%d %H:%M:%S.%f %t %F:%n] ")) {}

  static LogSinkRegistry& Instance();

  void Write(LogLevel level, time_t timestamp, int32_t usec, uint32_t tid,
             const char* file, int line, std::string&& message);
  void Flush();
  void Shutdown();

  // Default backend lifecycle (used by cyber/init.cc LoggingInit/StopLogger).
  void SetDefaultBackend(std::shared_ptr<LogBackend> backend);
  std::shared_ptr<LogBackend> GetDefaultBackend() const;

  std::shared_ptr<LogSink> SetCustomSink(std::shared_ptr<LogSink> sink);
  std::shared_ptr<LogSink> GetCustomSink() const;
  void SetFileLogEnabled(bool enabled);
  bool FileLogEnabled() const;

  std::shared_ptr<const LoggerSettings> GetSettingsSnapshot() const;
  std::shared_ptr<const std::string> GetLineFormatSnapshot() const;
  void SetSettings(const LoggerSettings& settings);
  void SetLineFormat(const std::string& format);
  void SetVerboseLevel(int level);
  int GetVerboseLevel() const;

 private:
  std::shared_ptr<LogBackend> default_backend_;
  std::shared_ptr<LogSink> custom_sink_;
  std::atomic<bool> file_log_enabled_{true};
  std::atomic<int> verbose_level_{0};
  std::shared_ptr<const std::string> line_format_;
  std::shared_ptr<const LoggerSettings> settings_;
};

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_LOGGER_LOG_SINK_H_
