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

#include "cyber/transport/dds/backend/fastrtps/participant_listener_impl.h"

#include <cstring>
#include <mutex>

#include "cyber/common/log.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace fastrtps {

namespace {

constexpr size_t kGuidPrefixSize = 12;
constexpr size_t kGuidEntitySize = 4;

DdsDiscoveryStatus ToDdsDiscoveryStatus(int status) {
  switch (status) {
#if CYBERRT_FASTRTPS_MAJOR >= 2
    case eprosima::fastrtps::rtps::ParticipantDiscoveryInfo::DISCOVERY_STATUS::
        CHANGED_QOS_PARTICIPANT:
      return DdsDiscoveryStatus::kChangedQos;
    case eprosima::fastrtps::rtps::ParticipantDiscoveryInfo::DISCOVERY_STATUS::
        REMOVED_PARTICIPANT:
      return DdsDiscoveryStatus::kRemoved;
    case eprosima::fastrtps::rtps::ParticipantDiscoveryInfo::DISCOVERY_STATUS::
        DROPPED_PARTICIPANT:
      return DdsDiscoveryStatus::kDropped;
    case eprosima::fastrtps::rtps::ParticipantDiscoveryInfo::DISCOVERY_STATUS::
        IGNORED_PARTICIPANT:
      return DdsDiscoveryStatus::kIgnored;
    default:
      return DdsDiscoveryStatus::kDiscovered;
#else
    case eprosima::fastrtps::rtps::DISCOVERY_STATUS::
        CHANGED_QOS_RTPSPARTICIPANT:
      return DdsDiscoveryStatus::kChangedQos;
    case eprosima::fastrtps::rtps::DISCOVERY_STATUS::REMOVED_RTPSPARTICIPANT:
      return DdsDiscoveryStatus::kRemoved;
    case eprosima::fastrtps::rtps::DISCOVERY_STATUS::DROPPED_RTPSPARTICIPANT:
      return DdsDiscoveryStatus::kDropped;
    default:
      return DdsDiscoveryStatus::kDiscovered;
#endif
  }
}

std::string GuidToString(const char* raw_guid) {
  return std::string(raw_guid, kGuidPrefixSize + kGuidEntitySize);
}

}  // namespace

ParticipantListenerImpl::ParticipantListenerImpl(
    DdsParticipantListener* listener)
    : listener_(listener) {}

ParticipantListenerImpl::~ParticipantListenerImpl() {}

void ParticipantListenerImpl::onParticipantDiscovery(
    eprosima::fastrtps::Participant* p,
#if CYBERRT_FASTRTPS_MAJOR >= 2
    eprosima::fastrtps::rtps::ParticipantDiscoveryInfo&& info) {
#else
    eprosima::fastrtps::ParticipantDiscoveryInfo info) {
#endif
  RETURN_IF_NULL(listener_);
  (void)p;

  DdsParticipantInfo pinfo;
#if CYBERRT_FASTRTPS_MAJOR >= 2
  pinfo.guid = GuidToString(
      reinterpret_cast<const char*>(&info.info.m_guid));
  pinfo.name = info.info.m_participantName.to_string();
  pinfo.status = ToDdsDiscoveryStatus(info.status);
#else
  pinfo.guid = GuidToString(
      reinterpret_cast<const char*>(&info.rtps.m_guid));
  pinfo.name = info.rtps.m_RTPSParticipantName;
  pinfo.status = ToDdsDiscoveryStatus(info.rtps.m_status);
#endif

  std::lock_guard<std::mutex> lock(mutex_);
  listener_->OnParticipantDiscovery(pinfo);
}

}  // namespace fastrtps
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo
