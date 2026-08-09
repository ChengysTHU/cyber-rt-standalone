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

#include "cyber/transport/dds/backend/fastrtps/participant_impl.h"

#include <arpa/inet.h>

#include <cstring>
#include <utility>

#include "cyber/common/log.h"
#include "cyber/transport/dds/backend/fastrtps/attributes_filler.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace fastrtps {

FastRtpsPublisher::~FastRtpsPublisher() {
  if (!shutdown_->load() && publisher_ != nullptr) {
    eprosima::fastrtps::Domain::removePublisher(publisher_);
  }
  publisher_ = nullptr;
}

bool FastRtpsPublisher::Write(const std::string& payload,
                              const DdsMessageInfo& info) {
  if (shutdown_->load() || publisher_ == nullptr) {
    return false;
  }

  UnderlayMessage m;
  m.data(payload);
  m.timestamp(info.timestamp);
  m.seq(info.seq);

  eprosima::fastrtps::rtps::WriteParams wparams;
  char* ptr = reinterpret_cast<char*>(
      &wparams.related_sample_identity().writer_guid());
  if (ptr != nullptr) {
    memcpy(ptr, info.sender_id.data(), kDdsIdentitySize);
    memcpy(ptr + kDdsIdentitySize, info.spare_id.data(), kDdsIdentitySize);
  }
  wparams.related_sample_identity().sequence_number().high =
      static_cast<int32_t>((info.seq_num & 0xFFFFFFFF00000000ULL) >> 32);
  wparams.related_sample_identity().sequence_number().low =
      static_cast<int32_t>(info.seq_num & 0xFFFFFFFFULL);

  return publisher_->write(reinterpret_cast<void*>(&m), wparams);
}

FastRtpsSubscriber::~FastRtpsSubscriber() {
  if (!shutdown_->load() && subscriber_ != nullptr) {
    eprosima::fastrtps::Domain::removeSubscriber(subscriber_);
  }
  subscriber_ = nullptr;
}

FastRtpsParticipant::FastRtpsParticipant()
    : shutdown_flag_(std::make_shared<std::atomic<bool>>(false)),
      participant_(nullptr) {}

FastRtpsParticipant::~FastRtpsParticipant() { Shutdown(); }

bool FastRtpsParticipant::Init(const DdsParticipantOptions& opt,
                               DdsParticipantListener* listener) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (participant_ != nullptr) {
    return true;
  }
  listener_impl_.reset(new ParticipantListenerImpl(listener));
  if (!CreateFastRtpsParticipant(opt, listener)) {
    listener_impl_.reset();
    return false;
  }
  return true;
}

bool FastRtpsParticipant::CreateFastRtpsParticipant(
    const DdsParticipantOptions& opt, DdsParticipantListener* /*listener*/) {
  eprosima::fastrtps::ParticipantAttributes attr;
#if CYBERRT_FASTRTPS_MAJOR >= 2
  attr.domainId = opt.domain_id;
#endif
  attr.rtps.port.domainIDGain = opt.domain_id_gain;
  attr.rtps.port.portBase = opt.port_base;
#if CYBERRT_FASTRTPS_MAJOR >= 2
  attr.rtps.builtin.discovery_config.use_SIMPLE_EndpointDiscoveryProtocol =
      true;
  attr.rtps.builtin.discovery_config.m_simpleEDP
      .use_PublicationReaderANDSubscriptionWriter = true;
  attr.rtps.builtin.discovery_config.m_simpleEDP
      .use_PublicationWriterANDSubscriptionReader = true;
  attr.rtps.builtin.discovery_config.leaseDuration.seconds =
      opt.lease_duration;
  attr.rtps.builtin.discovery_config.leaseDuration_announcementperiod.seconds =
      opt.announcement_period;
#else
  attr.rtps.defaultSendPort = opt.send_port;
  attr.rtps.use_IP6_to_send = false;
  attr.rtps.builtin.use_SIMPLE_RTPSParticipantDiscoveryProtocol = true;
  attr.rtps.builtin.use_SIMPLE_EndpointDiscoveryProtocol = true;
  attr.rtps.builtin.m_simpleEDP.use_PublicationReaderANDSubscriptionWriter =
      true;
  attr.rtps.builtin.m_simpleEDP.use_PublicationWriterANDSubscriptionReader =
      true;
  attr.rtps.builtin.domainId = opt.domain_id;
  attr.rtps.builtin.leaseDuration.seconds = opt.lease_duration;
  attr.rtps.builtin.leaseDuration_announcementperiod.seconds =
      opt.announcement_period;
#endif
  attr.rtps.setName(opt.name.c_str());

  eprosima::fastrtps::rtps::Locator_t locator;
  locator.port = 0;
#if CYBERRT_FASTRTPS_MAJOR >= 2
  locator.kind = LOCATOR_KIND_UDPv4;
  if (inet_pton(AF_INET, opt.ip.c_str(), &locator.address[0]) != 1) {
    AERROR << "invalid CYBER_IP: " << opt.ip;
    return false;
  }
#else
  RETURN_VAL_IF(!locator.set_IP4_address(opt.ip), false);
  locator.kind = LOCATOR_KIND_UDPv4;
#endif

  attr.rtps.defaultUnicastLocatorList.push_back(locator);
#if CYBERRT_FASTRTPS_MAJOR < 2
  attr.rtps.defaultOutLocatorList.push_back(locator);
#endif
  attr.rtps.builtin.metatrafficUnicastLocatorList.push_back(locator);

#if CYBERRT_FASTRTPS_MAJOR >= 2
  locator.kind = LOCATOR_KIND_UDPv4;
  memset(&locator.address[0], 0, 16);
  locator.address[0] = 239;
  locator.address[1] = 255;
  locator.address[2] = 0;
  locator.address[3] = 1;
#else
  locator.set_IP4_address(239, 255, 0, 1);
#endif
  attr.rtps.builtin.metatrafficMulticastLocatorList.push_back(locator);

  participant_ = eprosima::fastrtps::Domain::createParticipant(
      attr, listener_impl_.get());
  RETURN_VAL_IF_NULL(participant_, false);
  eprosima::fastrtps::Domain::registerType(participant_, &type_);
  return true;
}

std::unique_ptr<DdsPublisher> FastRtpsParticipant::CreatePublisher(
    const std::string& channel, const DdsTopicQos& qos) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (shutdown_flag_->load() || participant_ == nullptr) {
    return nullptr;
  }

  eprosima::fastrtps::PublisherAttributes pub_attr;
  RETURN_VAL_IF(
      !AttributesFiller::FillInPubAttr(channel, qos, &pub_attr), nullptr);
  eprosima::fastrtps::Publisher* pub =
      eprosima::fastrtps::Domain::createPublisher(participant_, pub_attr);
  RETURN_VAL_IF_NULL(pub, nullptr);
  return std::make_unique<FastRtpsPublisher>(pub, shutdown_flag_);
}

std::unique_ptr<DdsSubscriber> FastRtpsParticipant::CreateSubscriber(
    const std::string& channel, const DdsTopicQos& qos,
    DdsSubListener* listener) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (shutdown_flag_->load() || participant_ == nullptr ||
      listener == nullptr) {
    return nullptr;
  }

  eprosima::fastrtps::SubscriberAttributes sub_attr;
  RETURN_VAL_IF(
      !AttributesFiller::FillInSubAttr(channel, qos, &sub_attr), nullptr);
  auto sub_listener = std::make_shared<SubListener>(listener);
  eprosima::fastrtps::Subscriber* sub =
      eprosima::fastrtps::Domain::createSubscriber(participant_, sub_attr,
                                                   sub_listener.get());
  RETURN_VAL_IF_NULL(sub, nullptr);
  return std::make_unique<FastRtpsSubscriber>(sub, sub_listener,
                                              shutdown_flag_);
}

void FastRtpsParticipant::Shutdown() {
  if (shutdown_flag_->exchange(true)) {
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (participant_ != nullptr) {
    eprosima::fastrtps::Domain::removeParticipant(participant_);
    participant_ = nullptr;
  }
  listener_impl_.reset();
}

}  // namespace fastrtps
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo
