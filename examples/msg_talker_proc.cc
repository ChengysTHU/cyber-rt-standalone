/******************************************************************************
 * CyberRT standalone demo: cross-process talker with real proto messages.
 *
 * Publishes demo.chat.ChatMessage on /demo/chat and
 * demo.track.ObjectTrack on /demo/track.
 *****************************************************************************/

#include <chrono>
#include <iostream>
#include <memory>

#include "cyber/cyber.h"
#include "example_msgs/chat.pb.h"
#include "example_msgs/track.pb.h"

int main(int argc, char** argv) {
  if (!apollo::cyber::Init(argv[0])) {
    std::cerr << "[msg_talker_proc] cyber Init failed" << std::endl;
    return 2;
  }

  auto node = apollo::cyber::CreateNode("msg_talker_proc");
  auto chat_writer = node->CreateWriter<demo::chat::ChatMessage>("/demo/chat");
  auto track_writer =
      node->CreateWriter<demo::track::ObjectTrack>("/demo/track");
  if (chat_writer == nullptr || track_writer == nullptr) {
    std::cerr << "[msg_talker_proc] CreateWriter failed" << std::endl;
    return 2;
  }

  constexpr uint32_t kMessageCount = 100;
  for (uint32_t i = 0; i < kMessageCount; ++i) {
    auto chat = std::make_shared<demo::chat::ChatMessage>();
    chat->set_sender("talker");
    chat->set_text("hello #" + std::to_string(i));
    chat->set_timestamp_ms(i);
    chat_writer->Write(chat);

    auto track = std::make_shared<demo::track::ObjectTrack>();
    track->set_id(i);
    track->set_x(static_cast<float>(i) * 0.5f);
    track->set_y(static_cast<float>(i) * -0.5f);
    track->set_vx(1.0f);
    track->set_vy(0.0f);
    track_writer->Write(track);

    apollo::cyber::SleepFor(std::chrono::milliseconds(10));
  }

  std::cerr << "[msg_talker_proc] sent " << kMessageCount << " of each"
            << std::endl;
  apollo::cyber::Clear();
  return 0;
}
