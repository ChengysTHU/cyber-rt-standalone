/******************************************************************************
 * CyberRT standalone demo: node writer/reader over a channel.
 *
 * Run:
 *   export CYBER_PATH=/path/to/cyberrt/cyber
 *   ./talker_listener_demo
 *****************************************************************************/

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>

#include "cyber/cyber.h"
#include "cyber/message/raw_message.h"
#include "cyber/task/task.h"

using apollo::cyber::message::RawMessage;

int main(int argc, char** argv) {
  if (!apollo::cyber::Init(argv[0])) {
    std::cerr << "[talker_listener] cyber Init failed" << std::endl;
    return 2;
  }

  auto node = apollo::cyber::CreateNode("talker_listener");
  if (node == nullptr) {
    std::cerr << "[talker_listener] CreateNode failed" << std::endl;
    return 2;
  }
  constexpr char kChannel[] = "/demo/channel";
  constexpr uint32_t kMessageCount = 1000;

  std::atomic<uint32_t> received{0};
  auto reader =
      node->CreateReader<RawMessage>(kChannel, [&received](
                                                   const std::shared_ptr<
                                                       RawMessage>& msg) {
        ++received;
      });
  if (reader == nullptr) {
    std::cerr << "[talker_listener] CreateReader failed" << std::endl;
    return 2;
  }

  auto writer = node->CreateWriter<RawMessage>(kChannel);
  if (writer == nullptr) {
    std::cerr << "[talker_listener] CreateWriter failed" << std::endl;
    return 2;
  }
  for (uint32_t i = 0; i < kMessageCount; ++i) {
    auto msg = std::make_shared<RawMessage>("hello cyberrt #" +
                                            std::to_string(i));
    writer->Write(msg);
    apollo::cyber::SleepFor(std::chrono::milliseconds(1));
  }

  // Give the transport a moment to drain in-flight messages.
  for (int i = 0; i < 200 && received.load() < kMessageCount; ++i) {
    apollo::cyber::SleepFor(std::chrono::milliseconds(10));
  }

  std::cerr << "[talker_listener] sent " << kMessageCount << ", received "
            << received.load() << std::endl;
  apollo::cyber::Clear();

  return received.load() == kMessageCount ? 0 : 1;
}
