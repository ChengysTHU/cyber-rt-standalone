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

#include "cyber/transport/dds/backend/fastrtps/sub_listener.h"

#include <cstring>

#include "cyber/common/log.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace fastrtps {

SubListener::SubListener(DdsSubListener* callback) : callback_(callback) {}

SubListener::~SubListener() {}

void SubListener::onNewDataMessage(eprosima::fastrtps::Subscriber* sub) {
  RETURN_IF_NULL(sub);
  RETURN_IF_NULL(callback_);
  std::lock_guard<std::mutex> lock(mutex_);

  eprosima::fastrtps::SampleInfo_t m_info;
  UnderlayMessage m;
  RETURN_IF(!sub->takeNextData(reinterpret_cast<void*>(&m), &m_info));
#if CYBERRT_FASTRTPS_MAJOR >= 2
  RETURN_IF(m_info.sampleKind != eprosima::fastrtps::rtps::ALIVE);
#else
  RETURN_IF(m_info.sampleKind != eprosima::fastrtps::ALIVE);
#endif

  DdsMessageInfo info;
  char* ptr =
      reinterpret_cast<char*>(&m_info.related_sample_identity.writer_guid());
  if (ptr != nullptr) {
    memcpy(info.sender_id.data(), ptr, kDdsIdentitySize);
    memcpy(info.spare_id.data(), ptr + kDdsIdentitySize, kDdsIdentitySize);
  }
  info.seq_num =
      ((int64_t)m_info.related_sample_identity.sequence_number().high) << 32 |
      m_info.related_sample_identity.sequence_number().low;
  info.timestamp = m.timestamp();
  info.seq = m.seq();

  callback_->OnMessage(m.data(), info);
}

void SubListener::onSubscriptionMatched(
    eprosima::fastrtps::Subscriber* sub,
#if CYBERRT_FASTRTPS_MAJOR >= 2
    eprosima::fastrtps::rtps::MatchingInfo& info) {
#else
    eprosima::fastrtps::MatchingInfo& info) {
#endif
  (void)sub;
  (void)info;
}

}  // namespace fastrtps
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo
