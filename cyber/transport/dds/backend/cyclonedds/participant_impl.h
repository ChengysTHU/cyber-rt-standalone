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

#ifndef CYBER_TRANSPORT_DDS_BACKEND_CYCLONEDDS_PARTICIPANT_IMPL_H_
#define CYBER_TRANSPORT_DDS_BACKEND_CYCLONEDDS_PARTICIPANT_IMPL_H_

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "cyber/transport/dds/dds_types.h"
#include "dds/dds.h"
#include "underlay_message.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace cyclonedds {

class CycloneDdsPublisher : public DdsPublisher {
 public:
  CycloneDdsPublisher(dds_entity_t writer,
                      const std::shared_ptr<std::atomic<bool>>& shutdown)
      : writer_(writer), shutdown_(shutdown) {}
  ~CycloneDdsPublisher() override;

  bool Write(const std::string& payload, const DdsMessageInfo& info) override;

 private:
  dds_entity_t writer_;
  std::shared_ptr<std::atomic<bool>> shutdown_;
};

class CycloneDdsSubscriber : public DdsSubscriber {
 public:
  CycloneDdsSubscriber(dds_entity_t reader, dds_entity_t waitset,
                       DdsSubListener* listener,
                       const std::shared_ptr<std::atomic<bool>>& shutdown)
      : reader_(reader),
        waitset_(waitset),
        listener_(listener),
        shutdown_(shutdown) {
    thread_ = std::thread(&CycloneDdsSubscriber::PollLoop, this);
  }
  ~CycloneDdsSubscriber() override;

 private:
  void PollLoop();
  void Drain();

  dds_entity_t reader_;
  dds_entity_t waitset_;
  DdsSubListener* listener_;
  std::shared_ptr<std::atomic<bool>> shutdown_;
  std::thread thread_;
  std::atomic<bool> stop_{false};
};

class CycloneDdsParticipant : public DdsParticipant {
 public:
  CycloneDdsParticipant();
  ~CycloneDdsParticipant() override;

  bool Init(const DdsParticipantOptions& opt,
            DdsParticipantListener* listener) override;
  std::unique_ptr<DdsPublisher> CreatePublisher(
      const std::string& channel, const DdsTopicQos& qos) override;
  std::unique_ptr<DdsSubscriber> CreateSubscriber(
      const std::string& channel, const DdsTopicQos& qos,
      DdsSubListener* listener) override;
  void Shutdown() override;

 private:
  dds_entity_t participant_ = 0;
  dds_entity_t publisher_ = 0;
  DdsParticipantListener* discovery_listener_ = nullptr;
  std::shared_ptr<std::atomic<bool>> shutdown_flag_;
  std::mutex mutex_;
};

}  // namespace cyclonedds
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_TRANSPORT_DDS_BACKEND_CYCLONEDDS_PARTICIPANT_IMPL_H_
