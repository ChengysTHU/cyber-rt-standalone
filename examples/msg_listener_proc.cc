/******************************************************************************
 * CyberRT standalone demo: cross-process listener for real proto messages.
 *
 * Subscribes demo.chat.ChatMessage on /demo/chat and
 * demo.track.ObjectTrack on /demo/track, reports counts after 3 seconds.
 *****************************************************************************/

#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>

#include "cyber/cyber.h"
#include "example_msgs/chat.pb.h"
#include "example_msgs/track.pb.h"

int main(int argc, char** argv) {
  if (!apollo::cyber::Init(argv[0])) {
    std::cerr << "[msg_listener_proc] cyber Init failed" << std::endl;
    return 2;
  }

  auto node = apollo::cyber::CreateNode("msg_listener_proc");
  std::atomic<uint32_t> chat_count{0};
  std::atomic<uint32_t> track_count{0};
  auto chat_reader = node->CreateReader<demo::chat::ChatMessage>(
      "/demo/chat",
      [&chat_count](const std::shared_ptr<demo::chat::ChatMessage>& msg) {
        if (msg->sender() == "talker") {
          ++chat_count;
        }
      });
  auto track_reader = node->CreateReader<demo::track::ObjectTrack>(
      "/demo/track",
      [&track_count](const std::shared_ptr<demo::track::ObjectTrack>& msg) {
        if (msg->has_id()) {
          ++track_count;
        }
      });
  if (chat_reader == nullptr || track_reader == nullptr) {
    std::cerr << "[msg_listener_proc] CreateReader failed" << std::endl;
    return 2;
  }

  apollo::cyber::SleepFor(std::chrono::seconds(3));
  std::cerr << "[msg_listener_proc] chat=" << chat_count.load()
            << " track=" << track_count.load() << std::endl;
  apollo::cyber::Clear();

  return (chat_count.load() > 0 && track_count.load() > 0) ? 0 : 1;
}
