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

#ifndef CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_SUB_LISTENER_H_
#define CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_SUB_LISTENER_H_

#include <memory>
#include <mutex>
#include <string>

#include "cyber/transport/dds/backend/fastrtps/underlay_message.h"
#include "cyber/transport/dds/backend/fastrtps/underlay_message_type.h"
#include "cyber/transport/dds/dds_types.h"
#include "fastrtps/Domain.h"
#include "fastrtps/subscriber/SampleInfo.h"
#include "fastrtps/subscriber/Subscriber.h"
#include "fastrtps/subscriber/SubscriberListener.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace fastrtps {

class SubListener : public eprosima::fastrtps::SubscriberListener {
 public:
  explicit SubListener(DdsSubListener* callback);
  virtual ~SubListener();

  void onNewDataMessage(eprosima::fastrtps::Subscriber* sub) override;
  void onSubscriptionMatched(
      eprosima::fastrtps::Subscriber* sub,
#if CYBERRT_FASTRTPS_MAJOR >= 2
      eprosima::fastrtps::rtps::MatchingInfo& info) override;  // NOLINT
#else
      eprosima::fastrtps::MatchingInfo& info) override;  // NOLINT
#endif

 private:
  DdsSubListener* callback_;
  std::mutex mutex_;
};

}  // namespace fastrtps
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_TRANSPORT_DDS_BACKEND_FASTRTPS_SUB_LISTENER_H_
