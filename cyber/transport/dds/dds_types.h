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

/**
 * @file dds_types.h
 * @brief Backend-agnostic DDS abstraction used by the transport layer and the
 * service discovery layer of CyberRT.
 *
 * Supported backends (selected at build time via CYBERRT_DDS_BACKEND):
 *   - fastrtps1  : eProsima Fast-RTPS 1.x (Apollo official prebuilt 1.5.0)
 *   - fastdds2   : eProsima Fast DDS 2.x (legacy fastrtps API)
 *   - cyclonedds : Eclipse CycloneDDS (C API)
 */

#ifndef CYBER_TRANSPORT_DDS_DDS_TYPES_H_
#define CYBER_TRANSPORT_DDS_DDS_TYPES_H_

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include "cyber/proto/qos_profile.pb.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {

// Identity used to tag a message sender. Matches transport::ID_SIZE.
constexpr size_t kDdsIdentitySize = 8;

enum class DdsDiscoveryStatus {
  kDiscovered,
  kChangedQos,
  kRemoved,
  kDropped,
  kIgnored,
};

struct DdsParticipantInfo {
  // Raw 16-byte RTPS GUID of the remote participant.
  std::string guid;
  std::string name;
  DdsDiscoveryStatus status = DdsDiscoveryStatus::kDiscovered;
};

struct DdsMessageInfo {
  std::array<char, kDdsIdentitySize> sender_id = {};
  std::array<char, kDdsIdentitySize> spare_id = {};
  // Sequence number of the DDS sample (from the sample identity).
  uint64_t seq_num = 0;
  // Low 28 bits of the sender-side timestamp (nanoseconds).
  int32_t timestamp = 0;
  // Message sequence number embedded in the payload metadata.
  int32_t seq = 0;
  bool alive = true;
};

struct DdsParticipantOptions {
  std::string name;
  int send_port = 0;
  uint32_t domain_id = 80;
  uint16_t domain_id_gain = 200;
  uint16_t port_base = 10000;
  int32_t lease_duration = 12;
  int32_t announcement_period = 3;
  std::string ip = "127.0.0.1";
};

struct DdsTopicQos {
  proto::QosHistoryPolicy history =
      proto::QosHistoryPolicy::HISTORY_SYSTEM_DEFAULT;
  proto::QosDurabilityPolicy durability =
      proto::QosDurabilityPolicy::DURABILITY_SYSTEM_DEFAULT;
  proto::QosReliabilityPolicy reliability =
      proto::QosReliabilityPolicy::RELIABILITY_SYSTEM_DEFAULT;
  int32_t depth = -1;  // system default
  uint64_t mps = 0;
};

// Translates a proto QosProfile into the backend-agnostic DdsTopicQos.
void FillTopicQos(const proto::QosProfile& qos, DdsTopicQos* out);

class DdsParticipantListener {
 public:
  virtual void OnParticipantDiscovery(const DdsParticipantInfo& info) = 0;
  virtual ~DdsParticipantListener() = default;
};

class DdsSubListener {
 public:
  // payload: serialized message body; info: DDS-level metadata.
  virtual void OnMessage(const std::string& payload,
                         const DdsMessageInfo& info) = 0;
  virtual ~DdsSubListener() = default;
};

class DdsPublisher {
 public:
  virtual bool Write(const std::string& payload,
                     const DdsMessageInfo& info) = 0;
  virtual ~DdsPublisher() = default;
};

class DdsSubscriber {
 public:
  virtual ~DdsSubscriber() = default;
};

class DdsParticipant {
 public:
  virtual bool Init(const DdsParticipantOptions& opt,
                    DdsParticipantListener* listener) = 0;
  virtual std::unique_ptr<DdsPublisher> CreatePublisher(
      const std::string& channel, const DdsTopicQos& qos) = 0;
  virtual std::unique_ptr<DdsSubscriber> CreateSubscriber(
      const std::string& channel, const DdsTopicQos& qos,
      DdsSubListener* listener) = 0;
  virtual void Shutdown() = 0;
  virtual ~DdsParticipant() = default;
};

// Creates the participant implementation of the backend selected at build
// time. The caller owns the returned object.
std::unique_ptr<DdsParticipant> CreateDdsParticipant();

}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_TRANSPORT_DDS_DDS_TYPES_H_
