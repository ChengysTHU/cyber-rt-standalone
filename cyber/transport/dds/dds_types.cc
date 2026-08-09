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

#include "cyber/transport/dds/dds_types.h"

#if defined(CYBERRT_DDS_BACKEND_FASTRTPS1) || \
    defined(CYBERRT_DDS_BACKEND_FASTDDS2)
#include "cyber/transport/dds/backend/fastrtps/participant_impl.h"
#elif defined(CYBERRT_DDS_BACKEND_CYCLONEDDS)
#include "cyber/transport/dds/backend/cyclonedds/participant_impl.h"
#else
#error "No DDS backend selected: define CYBERRT_DDS_BACKEND_FASTRTPS1, \
CYBERRT_DDS_BACKEND_FASTDDS2 or CYBERRT_DDS_BACKEND_CYCLONEDDS"
#endif

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {

void FillTopicQos(const proto::QosProfile& qos, DdsTopicQos* out) {
  if (out == nullptr) {
    return;
  }
  out->history = qos.history();
  out->durability = qos.durability();
  out->reliability = qos.reliability();
  out->depth = qos.depth();
  out->mps = qos.mps();
}

std::unique_ptr<DdsParticipant> CreateDdsParticipant() {
#if defined(CYBERRT_DDS_BACKEND_FASTRTPS1) || \
    defined(CYBERRT_DDS_BACKEND_FASTDDS2)
  return std::make_unique<fastrtps::FastRtpsParticipant>();
#elif defined(CYBERRT_DDS_BACKEND_CYCLONEDDS)
  return std::make_unique<cyclonedds::CycloneDdsParticipant>();
#endif
}

}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo
