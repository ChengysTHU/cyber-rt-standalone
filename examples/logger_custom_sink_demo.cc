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

// Demonstrates integrating CyberRT logs into a client-owned logging system:
// a custom LogSink overrides the detailed WriteRecord(const LogRecord&)
// callback to get source location (file:line), thread id and sub-second
// timing, then formats its own lines into its own file.  The default file
// backend is switched off before Init, so no CyberRT module files are created
// and every record (including init-time ones) goes to the client sink.

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>

#include "cyber/cyber.h"

namespace {

class ClientLogSink : public apollo::cyber::logger::LogSink {
 public:
  explicit ClientLogSink(const std::string& path) : out_(path) {}

  void WriteRecord(const apollo::cyber::logger::LogRecord& record) override {
    std::lock_guard<std::mutex> lock(mutex_);
    struct tm tm_time;
    localtime_r(&record.timestamp, &tm_time);
    char stamp[64];
    snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d:%02d.%06d",
             1900 + tm_time.tm_year, 1 + tm_time.tm_mon, tm_time.tm_mday,
             tm_time.tm_hour, tm_time.tm_min, tm_time.tm_sec, record.usec);
    out_ << "[" << stamp << "][tid=" << record.tid << "]["
         << static_cast<int>(record.level) << "]["
         << (record.file != nullptr ? record.file : "?") << ":" << record.line
         << "] " << record.message << std::endl;
    ++count_;
  }

  size_t count() {
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
  }

 private:
  std::mutex mutex_;
  std::ofstream out_;
  size_t count_ = 0;
};

}  // namespace

int main(int argc, char* argv[]) {
  auto sink = std::make_shared<ClientLogSink>("client_sink.log");
  apollo::cyber::logger::SetLogSink(sink);
  apollo::cyber::logger::SetFileLogEnabled(false);

  if (!apollo::cyber::Init(argv[0])) {
    std::cerr << "[custom_sink_demo] cyber Init failed" << std::endl;
    return 1;
  }

  AINFO << "custom sink info message";
  AWARN << "custom sink warn message";
  AERROR << "custom sink error message";
  AINFO_IF(true) << "custom sink if message";

  apollo::cyber::SleepFor(std::chrono::milliseconds(50));
  apollo::cyber::Clear();

  std::cerr << "[custom_sink_demo] client sink wrote " << sink->count()
            << " records" << std::endl;
  return sink->count() > 0 ? 0 : 1;
}
