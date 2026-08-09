/******************************************************************************
 * CyberRT standalone demo: cross-process listener.
 *
 * Run with talker_proc in another process:
 *   export CYBER_PATH=/path/to/cyberrt/cyber
 *   ./listener_proc & ./talker_proc
 *****************************************************************************/

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>

#include "cyber/cyber.h"
#include "cyber/message/raw_message.h"
#include "cyber/task/task.h"

using apollo::cyber::message::RawMessage;

int main(int argc, char** argv) {
  if (!apollo::cyber::Init(argv[0])) {
    std::cerr << "[listener_proc] cyber Init failed" << std::endl;
    return 2;
  }

  auto node = apollo::cyber::CreateNode("listener_proc");
  std::atomic<uint32_t> received{0};
  auto reader = node->CreateReader<RawMessage>(
      "/demo/cross_channel", [&received](const std::shared_ptr<RawMessage>&) {
        ++received;
      });
  if (reader == nullptr) {
    std::cerr << "[listener_proc] CreateReader failed" << std::endl;
    return 2;
  }

  // Listen for 3 seconds, then report.
  apollo::cyber::SleepFor(std::chrono::seconds(3));
  std::cerr << "[listener_proc] received " << received.load() << std::endl;
  apollo::cyber::Clear();

  return received.load() > 0 ? 0 : 1;
}
