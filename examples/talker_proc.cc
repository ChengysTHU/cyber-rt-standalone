/******************************************************************************
 * CyberRT standalone demo: cross-process talker.
 *
 * Run with listener_proc in another process:
 *   export CYBER_PATH=/path/to/cyberrt/cyber
 *   ./listener_proc & ./talker_proc
 *****************************************************************************/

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
    std::cerr << "[talker_proc] cyber Init failed" << std::endl;
    return 2;
  }

  auto node = apollo::cyber::CreateNode("talker_proc");
  auto writer =
      node->CreateWriter<RawMessage>("/demo/cross_channel");
  if (writer == nullptr) {
    std::cerr << "[talker_proc] CreateWriter failed" << std::endl;
    return 2;
  }

  constexpr uint32_t kMessageCount = 100;
  for (uint32_t i = 0; i < kMessageCount; ++i) {
    auto msg =
        std::make_shared<RawMessage>("cross-process hello #" +
                                     std::to_string(i));
    writer->Write(msg);
    apollo::cyber::SleepFor(std::chrono::milliseconds(10));
  }

  std::cerr << "[talker_proc] sent " << kMessageCount << std::endl;
  apollo::cyber::Clear();
  return 0;
}
