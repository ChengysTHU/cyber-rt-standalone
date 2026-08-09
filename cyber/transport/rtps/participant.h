/******************************************************************************
 * Copyright 2018 The Apollo Authors. All Rights Reserved.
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

#ifndef CYBER_TRANSPORT_RTPS_PARTICIPANT_H_
#define CYBER_TRANSPORT_RTPS_PARTICIPANT_H_

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "cyber/proto/role_attributes.pb.h"
#include "cyber/common/export.h"
#include "cyber/transport/dds/dds_types.h"

namespace apollo {
namespace cyber {
namespace transport {

class Participant;
using ParticipantPtr = std::shared_ptr<Participant>;

class CYBER_API Participant {
 public:
  Participant(const std::string& name, int send_port,
              dds::DdsParticipantListener* listener = nullptr);
  virtual ~Participant();

  void Shutdown();

  bool is_shutdown() const { return shutdown_.load(); }
  dds::DdsParticipant* dds_participant();

  // Creates an endpoint on this participant. The participant keeps ownership
  // of the endpoint; the returned raw pointer stays valid until Shutdown().
  dds::DdsPublisher* CreatePublisher(const std::string& channel_name,
                                     const proto::QosProfile& qos);
  dds::DdsSubscriber* CreateSubscriber(const std::string& channel_name,
                                       const proto::QosProfile& qos,
                                       dds::DdsSubListener* listener);

 private:
  void InitImpl(const std::string& name, int send_port,
                dds::DdsParticipantListener* listener);

  std::atomic<bool> shutdown_;
  std::string name_;
  int send_port_;
  std::unique_ptr<dds::DdsParticipant> impl_;
  std::vector<std::unique_ptr<dds::DdsPublisher>> publishers_;
  std::vector<std::unique_ptr<dds::DdsSubscriber>> subscribers_;
  std::mutex mutex_;
};

}  // namespace transport
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_TRANSPORT_RTPS_PARTICIPANT_H_
