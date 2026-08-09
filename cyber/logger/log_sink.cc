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

#include "cyber/logger/log_sink.h"

#include <cstdio>
#include <ctime>
#include <utility>

namespace apollo {
namespace cyber {
namespace logger {

LoggerSettings GetLoggerSettings() {
  auto snapshot = internal::LogSinkRegistry::Instance().GetSettingsSnapshot();
  return *snapshot;
}

void SetLoggerSettings(const LoggerSettings& settings) {
  internal::LogSinkRegistry::Instance().SetSettings(settings);
}

void SetVerboseLevel(int level) {
  internal::LogSinkRegistry::Instance().SetVerboseLevel(level);
}

int GetVerboseLevel() {
  return internal::LogSinkRegistry::Instance().GetVerboseLevel();
}

std::shared_ptr<LogSink> SetLogSink(std::shared_ptr<LogSink> sink) {
  return internal::LogSinkRegistry::Instance().SetCustomSink(
      std::move(sink));
}

std::shared_ptr<LogSink> GetLogSink() {
  return internal::LogSinkRegistry::Instance().GetCustomSink();
}

void SetFileLogEnabled(bool enabled) {
  internal::LogSinkRegistry::Instance().SetFileLogEnabled(enabled);
}

bool FileLogEnabled() {
  return internal::LogSinkRegistry::Instance().FileLogEnabled();
}

void SetLogLineFormat(const std::string& format) {
  internal::LogSinkRegistry::Instance().SetLineFormat(format);
}

std::string GetLogLineFormat() {
  auto snapshot =
      internal::LogSinkRegistry::Instance().GetLineFormatSnapshot();
  return *snapshot;
}

std::string FormatLogLine(LogLevel level, time_t timestamp, int32_t usec,
                          uint32_t tid, const char* file, int line,
                          const std::string& message,
                          const std::string& format) {
  struct tm tm_time;
  localtime_r(&timestamp, &tm_time);

  std::string out;
  out.reserve(format.size() + message.size() + 48);
  char buf[32];
  for (size_t i = 0; i < format.size(); ++i) {
    const char c = format[i];
    if (c != '%' || i + 1 >= format.size()) {
      out += c;
      continue;
    }
    const char token = format[++i];
    switch (token) {
      case 'L':
        out += LogLevelChar(level);
        break;
      case 'Y':
        snprintf(buf, sizeof(buf), "%04d", 1900 + tm_time.tm_year);
        out += buf;
        break;
      case 'm':
        snprintf(buf, sizeof(buf), "%02d", 1 + tm_time.tm_mon);
        out += buf;
        break;
      case 'd':
        snprintf(buf, sizeof(buf), "%02d", tm_time.tm_mday);
        out += buf;
        break;
      case 'H':
        snprintf(buf, sizeof(buf), "%02d", tm_time.tm_hour);
        out += buf;
        break;
      case 'M':
        snprintf(buf, sizeof(buf), "%02d", tm_time.tm_min);
        out += buf;
        break;
      case 'S':
        snprintf(buf, sizeof(buf), "%02d", tm_time.tm_sec);
        out += buf;
        break;
      case 'f':
        snprintf(buf, sizeof(buf), "%06d", usec);
        out += buf;
        break;
      case 't':
        snprintf(buf, sizeof(buf), "%5u", tid);
        out += buf;
        break;
      case 'F':
        out += file != nullptr ? file : "";
        break;
      case 'n':
        snprintf(buf, sizeof(buf), "%d", line);
        out += buf;
        break;
      case '%':
        out += '%';
        break;
      default:
        // Unknown tokens are kept literally.
        out += '%';
        out += token;
        break;
    }
  }
  out += message;
  out += '\n';
  return out;
}

void ConsoleLogSink::WriteRecord(const LogRecord& record) {
  fwrite(record.message.data(), 1, record.message.size(), stdout);
  fputc('\n', stdout);
}

void NullLogSink::WriteRecord(const LogRecord& record) {
  (void)record;
}

namespace internal {

LogSinkRegistry& LogSinkRegistry::Instance() {
  static LogSinkRegistry instance;
  return instance;
}

void LogSinkRegistry::Write(LogLevel level, time_t timestamp, int32_t usec,
                            uint32_t tid, const char* file, int line,
                            std::string&& message) {
  std::shared_ptr<LogBackend> backend = std::atomic_load(&default_backend_);
  std::shared_ptr<LogSink> custom_sink = std::atomic_load(&custom_sink_);

  LogRecord record;
  record.level = level;
  record.timestamp = timestamp;
  record.usec = usec;
  record.tid = tid;
  record.file = file;
  record.line = line;
  record.message = std::move(message);

  // Custom sink first: it must observe the record even when the default
  // backend terminates the process on FATAL (e.g. the glog backend aborts
  // inside glog before returning).
  if (custom_sink) {
    custom_sink->WriteRecord(record);
  }
  if (file_log_enabled_.load(std::memory_order_relaxed) && backend) {
    backend->WriteRecord(record);
  }
}

void LogSinkRegistry::Flush() {
  std::shared_ptr<LogBackend> backend = std::atomic_load(&default_backend_);
  std::shared_ptr<LogSink> custom_sink = std::atomic_load(&custom_sink_);
  if (file_log_enabled_.load(std::memory_order_relaxed) && backend) {
    backend->Flush();
  }
  if (custom_sink) {
    custom_sink->Flush();
  }
}

void LogSinkRegistry::Shutdown() {
  std::shared_ptr<LogBackend> backend =
      std::atomic_exchange(&default_backend_, std::shared_ptr<LogBackend>());
  std::atomic_store(&custom_sink_, std::shared_ptr<LogSink>());
  if (backend) {
    backend->Stop();
  }
}

void LogSinkRegistry::SetDefaultBackend(std::shared_ptr<LogBackend> backend) {
  std::atomic_store(&default_backend_, std::move(backend));
}

std::shared_ptr<LogBackend> LogSinkRegistry::GetDefaultBackend() const {
  return std::atomic_load(&default_backend_);
}

std::shared_ptr<LogSink> LogSinkRegistry::SetCustomSink(
    std::shared_ptr<LogSink> sink) {
  std::shared_ptr<LogSink> old =
      std::atomic_exchange(&custom_sink_, std::move(sink));
  return old;
}

std::shared_ptr<LogSink> LogSinkRegistry::GetCustomSink() const {
  return std::atomic_load(&custom_sink_);
}

void LogSinkRegistry::SetFileLogEnabled(bool enabled) {
  file_log_enabled_.store(enabled, std::memory_order_relaxed);
}

bool LogSinkRegistry::FileLogEnabled() const {
  return file_log_enabled_.load(std::memory_order_relaxed);
}

std::shared_ptr<const LoggerSettings>
LogSinkRegistry::GetSettingsSnapshot() const {
  return std::atomic_load(&settings_);
}

std::shared_ptr<const std::string>
LogSinkRegistry::GetLineFormatSnapshot() const {
  return std::atomic_load(&line_format_);
}

void LogSinkRegistry::SetSettings(const LoggerSettings& settings) {
  std::atomic_store(&settings_,
                    std::make_shared<const LoggerSettings>(settings));
}

void LogSinkRegistry::SetLineFormat(const std::string& format) {
  std::atomic_store(&line_format_,
                    std::make_shared<const std::string>(format));
}

void LogSinkRegistry::SetVerboseLevel(int level) {
  verbose_level_.store(level, std::memory_order_relaxed);
}

int LogSinkRegistry::GetVerboseLevel() const {
  return verbose_level_.load(std::memory_order_relaxed);
}

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo
