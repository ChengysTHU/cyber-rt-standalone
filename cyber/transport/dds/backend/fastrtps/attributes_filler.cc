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

#include "cyber/transport/dds/backend/fastrtps/attributes_filler.h"

#include <limits>

#include "cyber/common/log.h"
#include "cyber/transport/qos/qos_profile_conf.h"

namespace apollo {
namespace cyber {
namespace transport {

AttributesFiller::AttributesFiller() {}
AttributesFiller::~AttributesFiller() {}

bool AttributesFiller::FillInPubAttr(
    const std::string& channel_name, const dds::DdsTopicQos& qos,
    eprosima::fastrtps::PublisherAttributes* pub_attr) {
  RETURN_VAL_IF_NULL(pub_attr, false);

  pub_attr->topic.topicName = channel_name;
  pub_attr->topic.topicDataType = "UnderlayMessage";
#if CYBERRT_FASTRTPS_MAJOR >= 2
  pub_attr->topic.topicKind = eprosima::fastrtps::rtps::NO_KEY;
#else
  pub_attr->topic.topicKind = eprosima::fastrtps::NO_KEY;
#endif

  switch (qos.history) {
    case proto::QosHistoryPolicy::HISTORY_KEEP_LAST:
      pub_attr->topic.historyQos.kind =
          eprosima::fastrtps::KEEP_LAST_HISTORY_QOS;
      break;
    case proto::QosHistoryPolicy::HISTORY_KEEP_ALL:
      pub_attr->topic.historyQos.kind =
          eprosima::fastrtps::KEEP_ALL_HISTORY_QOS;
      break;
    default:
      break;
  }

  switch (qos.durability) {
    case proto::QosDurabilityPolicy::DURABILITY_TRANSIENT_LOCAL:
      pub_attr->qos.m_durability.kind =
          eprosima::fastrtps::TRANSIENT_LOCAL_DURABILITY_QOS;
      break;
    case proto::QosDurabilityPolicy::DURABILITY_VOLATILE:
      pub_attr->qos.m_durability.kind =
          eprosima::fastrtps::VOLATILE_DURABILITY_QOS;
      break;
    default:
      break;
  }

  switch (qos.reliability) {
    case proto::QosReliabilityPolicy::RELIABILITY_BEST_EFFORT:
      pub_attr->qos.m_reliability.kind =
          eprosima::fastrtps::BEST_EFFORT_RELIABILITY_QOS;
      break;
    case proto::QosReliabilityPolicy::RELIABILITY_RELIABLE:
      pub_attr->qos.m_reliability.kind =
          eprosima::fastrtps::RELIABLE_RELIABILITY_QOS;
      break;
    default:
      break;
  }

  if (qos.depth != QosProfileConf::QOS_HISTORY_DEPTH_SYSTEM_DEFAULT) {
    pub_attr->topic.historyQos.depth = static_cast<int32_t>(qos.depth);
  }

  // ensure the history depth is at least the requested queue size
  if (pub_attr->topic.historyQos.depth < 0) {
    return false;
  }

  // transform messages per second to rtps heartbeat
  // set default heartbeat period
  pub_attr->times.heartbeatPeriod.seconds = 1;
#if CYBERRT_FASTRTPS_MAJOR >= 2
  pub_attr->times.heartbeatPeriod.fraction(0);
#else
  pub_attr->times.heartbeatPeriod.fraction = 0;
#endif
  if (qos.mps != 0) {
    uint64_t mps = qos.mps;

    // adapt heartbeat period
    if (mps > 1024) {
      mps = 1024;
    } else if (mps < 64) {
      mps = 64;
    }

    uint64_t fractions = (256ull << 32) / mps;
    uint32_t fraction = fractions & 0xffffffff;
    int32_t seconds = static_cast<int32_t>(fractions >> 32);

    pub_attr->times.heartbeatPeriod.seconds = seconds;
#if CYBERRT_FASTRTPS_MAJOR >= 2
    pub_attr->times.heartbeatPeriod.fraction(fraction);
#else
    pub_attr->times.heartbeatPeriod.fraction = fraction;
#endif
  }

  pub_attr->qos.m_publishMode.kind =
      eprosima::fastrtps::ASYNCHRONOUS_PUBLISH_MODE;
#if CYBERRT_FASTRTPS_MAJOR >= 2
  pub_attr->historyMemoryPolicy =
      eprosima::fastrtps::rtps::DYNAMIC_RESERVE_MEMORY_MODE;
#else
  pub_attr->historyMemoryPolicy =
      eprosima::fastrtps::DYNAMIC_RESERVE_MEMORY_MODE;
#endif
  pub_attr->topic.resourceLimitsQos.max_samples = 10000;

  return true;
}

bool AttributesFiller::FillInSubAttr(
    const std::string& channel_name, const dds::DdsTopicQos& qos,
    eprosima::fastrtps::SubscriberAttributes* sub_attr) {
  RETURN_VAL_IF_NULL(sub_attr, false);
  sub_attr->topic.topicName = channel_name;
  sub_attr->topic.topicDataType = "UnderlayMessage";
#if CYBERRT_FASTRTPS_MAJOR >= 2
  sub_attr->topic.topicKind = eprosima::fastrtps::rtps::NO_KEY;
#else
  sub_attr->topic.topicKind = eprosima::fastrtps::NO_KEY;
#endif

  switch (qos.history) {
    case proto::QosHistoryPolicy::HISTORY_KEEP_LAST:
      sub_attr->topic.historyQos.kind =
          eprosima::fastrtps::KEEP_LAST_HISTORY_QOS;
      break;
    case proto::QosHistoryPolicy::HISTORY_KEEP_ALL:
      sub_attr->topic.historyQos.kind =
          eprosima::fastrtps::KEEP_ALL_HISTORY_QOS;
      break;
    default:
      break;
  }

  switch (qos.durability) {
    case proto::QosDurabilityPolicy::DURABILITY_TRANSIENT_LOCAL:
      sub_attr->qos.m_durability.kind =
          eprosima::fastrtps::TRANSIENT_LOCAL_DURABILITY_QOS;
      break;
    case proto::QosDurabilityPolicy::DURABILITY_VOLATILE:
      sub_attr->qos.m_durability.kind =
          eprosima::fastrtps::VOLATILE_DURABILITY_QOS;
      break;
    default:
      break;
  }

  switch (qos.reliability) {
    case proto::QosReliabilityPolicy::RELIABILITY_BEST_EFFORT:
      sub_attr->qos.m_reliability.kind =
          eprosima::fastrtps::BEST_EFFORT_RELIABILITY_QOS;
      break;
    case proto::QosReliabilityPolicy::RELIABILITY_RELIABLE:
      sub_attr->qos.m_reliability.kind =
          eprosima::fastrtps::RELIABLE_RELIABILITY_QOS;
      break;
    default:
      break;
  }

  if (qos.depth != QosProfileConf::QOS_HISTORY_DEPTH_SYSTEM_DEFAULT) {
    sub_attr->topic.historyQos.depth = static_cast<int32_t>(qos.depth);
  }

  // ensure the history depth is at least the requested queue size
  if (sub_attr->topic.historyQos.depth < 0) {
    return false;
  }

#if CYBERRT_FASTRTPS_MAJOR >= 2
  sub_attr->historyMemoryPolicy =
      eprosima::fastrtps::rtps::DYNAMIC_RESERVE_MEMORY_MODE;
#else
  sub_attr->historyMemoryPolicy =
      eprosima::fastrtps::DYNAMIC_RESERVE_MEMORY_MODE;
#endif
  sub_attr->topic.resourceLimitsQos.max_samples = 10000;

  return true;
}

}  // namespace transport
}  // namespace cyber
}  // namespace apollo
