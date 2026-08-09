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
LoggerSettings GetLoggerSettings();
void SetLoggerSettings(const LoggerSettings& settings);

// Public sink interface.  Every CyberRT log line (message content carries the
// "[module]" prefix) is delivered to an installed custom sink; the default
// file backend is selected by SetFileLogEnabled.  Custom sinks are invoked on
// the thread that produced the log message and receive the content without a
// formatted header, so they are free to apply their own layout.
class LogSink {
 public:
  virtual ~LogSink() = default;
  virtual void Write(LogLevel level, time_t timestamp, const char* message,
                     size_t message_len) = 0;
  virtual void Flush() {}
};

// Install/query the custom sink.  Returns the previously installed sink.
std::shared_ptr<LogSink> SetLogSink(std::shared_ptr<LogSink> sink);
std::shared_ptr<LogSink> GetLogSink();

// Toggle the default file backend (AsyncLogger + LogFileObject).  When
// disabled no module log files are produced; a custom sink (if installed)
// remains the only consumer.
void SetFileLogEnabled(bool enabled);
bool FileLogEnabled();

// Line header template used by the default file backend.  Tokens:
//   %L %Y %m %d %H %M %S %f %t %F %n %%
// (see docs/logger_redesign.md section 6.3).  Default:
//   "%L%Y%m%d %H:%M:%S.%f %t %F:%n] "  (byte-identical to glog)
void SetLogLineFormat(const std::string& format);
std::string GetLogLineFormat();

// Compose one complete log line: formatted header + message + trailing '\n'.
std::string FormatLogLine(LogLevel level, time_t timestamp, int32_t usec,
                          uint32_t tid, const char* file, int line,
                          const std::string& message,
                          const std::string& format);

// Built-in sinks.
class ConsoleLogSink : public LogSink {
 public:
  void Write(LogLevel level, time_t timestamp, const char* message,
             size_t message_len) override;
};

class NullLogSink : public LogSink {
 public:
  void Write(LogLevel level, time_t timestamp, const char* message,
             size_t message_len) override;
};

class AsyncLogger;

namespace internal {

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

  // File backend lifecycle (used by cyber/init.cc LoggingInit/StopLogger).
  void SetFileLogger(std::shared_ptr<AsyncLogger> logger);
  std::shared_ptr<AsyncLogger> GetFileLogger() const;

  std::shared_ptr<LogSink> SetCustomSink(std::shared_ptr<LogSink> sink);
  std::shared_ptr<LogSink> GetCustomSink() const;
  void SetFileLogEnabled(bool enabled);
  bool FileLogEnabled() const;

  std::shared_ptr<const LoggerSettings> GetSettingsSnapshot() const;
  std::shared_ptr<const std::string> GetLineFormatSnapshot() const;
  void SetSettings(const LoggerSettings& settings);
  void SetLineFormat(const std::string& format);

 private:
  std::shared_ptr<AsyncLogger> file_logger_;
  std::shared_ptr<LogSink> custom_sink_;
  std::atomic<bool> file_log_enabled_{true};
  std::shared_ptr<const std::string> line_format_;
  std::shared_ptr<const LoggerSettings> settings_;
};

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_LOGGER_LOG_SINK_H_
