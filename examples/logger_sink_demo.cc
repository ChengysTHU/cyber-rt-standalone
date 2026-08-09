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

// Demonstrates the stage-2 LogSink redirection API: a custom sink receives
// every CyberRT log line (level + content with the [module] prefix) while the
// default file backend is switched off, so no module log files are produced.

#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "cyber/cyber.h"

namespace {

class CollectingSink : public apollo::cyber::logger::LogSink {
 public:
  void Write(apollo::cyber::logger::LogLevel level, time_t timestamp,
             const char* message, size_t message_len) override {
    (void)timestamp;
    received_.emplace_back(level, std::string(message, message_len));
  }

  const std::vector<
      std::pair<apollo::cyber::logger::LogLevel, std::string>>&
  received() const {
    return received_;
  }

 private:
  std::vector<std::pair<apollo::cyber::logger::LogLevel, std::string>>
      received_;
};

}  // namespace

int main(int argc, char* argv[]) {
  if (!apollo::cyber::Init(argv[0])) {
    std::cerr << "[sink_demo] cyber Init failed" << std::endl;
    return 1;
  }

  auto sink = std::make_shared<CollectingSink>();
  apollo::cyber::logger::SetLogSink(sink);
  apollo::cyber::logger::SetFileLogEnabled(false);

  AINFO << "sink info message";
  AWARN << "sink warn message";
  AERROR << "sink error message";
  AINFO_IF(true) << "sink if message";

  std::cerr << "[sink_demo] sink received " << sink->received().size()
            << " messages" << std::endl;
  for (const auto& entry : sink->received()) {
    std::cerr << "[sink_demo] level="
              << static_cast<int>(entry.first) << " " << entry.second
              << std::endl;
  }

  apollo::cyber::Clear();
  return sink->received().size() >= 4 ? 0 : 1;
}
