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

#ifndef CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_PARTICIPANT_IMPL_H_
#define CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_PARTICIPANT_IMPL_H_

#include <atomic>
#include <memory>
#include <mutex>
#include <string>

#include "cyber/transport/dds/backend/fastrtps/participant_listener_impl.h"
#include "cyber/transport/dds/backend/fastrtps/sub_listener.h"
#include "cyber/transport/dds/backend/fastrtps/underlay_message_type.h"
#include "cyber/transport/dds/dds_types.h"
#include "fastrtps/Domain.h"
#include "fastrtps/attributes/ParticipantAttributes.h"
#include "fastrtps/participant/Participant.h"
#include "fastrtps/publisher/Publisher.h"
#include "fastrtps/subscriber/Subscriber.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace fastrtps {

class FastRtpsPublisher : public DdsPublisher {
 public:
  FastRtpsPublisher(eprosima::fastrtps::Publisher* publisher,
                    const std::shared_ptr<std::atomic<bool>>& shutdown)
      : publisher_(publisher), shutdown_(shutdown) {}
  ~FastRtpsPublisher() override;

  bool Write(const std::string& payload, const DdsMessageInfo& info) override;

 private:
  eprosima::fastrtps::Publisher* publisher_;
  std::shared_ptr<std::atomic<bool>> shutdown_;
};

class FastRtpsSubscriber : public DdsSubscriber {
 public:
  FastRtpsSubscriber(eprosima::fastrtps::Subscriber* subscriber,
                     std::shared_ptr<SubListener> listener,
                     const std::shared_ptr<std::atomic<bool>>& shutdown)
      : subscriber_(subscriber),
        listener_(std::move(listener)),
        shutdown_(shutdown) {}
  ~FastRtpsSubscriber() override;

 private:
  eprosima::fastrtps::Subscriber* subscriber_;
  std::shared_ptr<SubListener> listener_;
  std::shared_ptr<std::atomic<bool>> shutdown_;
};

class FastRtpsParticipant : public DdsParticipant {
 public:
  FastRtpsParticipant();
  ~FastRtpsParticipant() override;

  bool Init(const DdsParticipantOptions& opt,
            DdsParticipantListener* listener) override;
  std::unique_ptr<DdsPublisher> CreatePublisher(
      const std::string& channel, const DdsTopicQos& qos) override;
  std::unique_ptr<DdsSubscriber> CreateSubscriber(
      const std::string& channel, const DdsTopicQos& qos,
      DdsSubListener* listener) override;
  void Shutdown() override;

 private:
  bool CreateFastRtpsParticipant(const DdsParticipantOptions& opt,
                                 DdsParticipantListener* listener);

  std::shared_ptr<std::atomic<bool>> shutdown_flag_;
  eprosima::fastrtps::Participant* participant_;
  std::unique_ptr<ParticipantListenerImpl> listener_impl_;
  UnderlayMessageType type_;
  std::mutex mutex_;
};

}  // namespace fastrtps
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_PARTICIPANT_IMPL_H_
