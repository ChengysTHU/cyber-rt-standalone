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

#ifndef CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_PARTICIPANT_LISTENER_IMPL_H_
#define CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_PARTICIPANT_LISTENER_IMPL_H_

#include "cyber/transport/dds/dds_types.h"
#include "fastrtps/Domain.h"
#include "fastrtps/participant/Participant.h"
#include "fastrtps/participant/ParticipantListener.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace fastrtps {

class ParticipantListenerImpl : public eprosima::fastrtps::ParticipantListener {
 public:
  explicit ParticipantListenerImpl(DdsParticipantListener* listener);
  virtual ~ParticipantListenerImpl();

  void onParticipantDiscovery(
      eprosima::fastrtps::Participant* p,
#if CYBERRT_FASTRTPS_MAJOR >= 2
      eprosima::fastrtps::rtps::ParticipantDiscoveryInfo&& info) override;
#else
      eprosima::fastrtps::ParticipantDiscoveryInfo info) override;
#endif

 private:
  DdsParticipantListener* listener_;
  std::mutex mutex_;
};

}  // namespace fastrtps
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_PARTICIPANT_LISTENER_IMPL_H_
