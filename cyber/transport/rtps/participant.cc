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

#include "cyber/transport/rtps/participant.h"

#include "cyber/common/global_data.h"
#include "cyber/common/log.h"
#include "cyber/proto/transport_conf.pb.h"

namespace apollo {
namespace cyber {
namespace transport {

Participant::Participant(const std::string& name, int send_port,
                         dds::DdsParticipantListener* listener)
    : shutdown_(false),
      name_(name),
      send_port_(send_port) {
  InitImpl(name, send_port, listener);
}

Participant::~Participant() {}

void Participant::Shutdown() {
  if (shutdown_.exchange(true)) {
    return;
  }

  std::lock_guard<std::mutex> lk(mutex_);
  publishers_.clear();
  subscribers_.clear();
  if (impl_ != nullptr) {
    impl_->Shutdown();
    impl_.reset();
  }
}

dds::DdsParticipant* Participant::dds_participant() {
  if (shutdown_.load()) {
    return nullptr;
  }

  std::lock_guard<std::mutex> lk(mutex_);
  return impl_.get();
}

void Participant::InitImpl(
    const std::string& name, int send_port,
    dds::DdsParticipantListener* listener) {
  dds::DdsParticipantOptions opt;
  opt.name = name;
  opt.send_port = send_port;

  const char* val = ::getenv("CYBER_DOMAIN_ID");
  if (val != nullptr) {
    try {
      opt.domain_id = static_cast<uint32_t>(std::stoi(val));
    } catch (const std::exception& e) {
      AERROR << "convert domain_id error " << e.what();
      return;
    }
  }

  auto part_attr_conf = std::make_shared<proto::RtpsParticipantAttr>();
  auto& global_conf = common::GlobalData::Instance()->Config();
  if (global_conf.has_transport_conf() &&
      global_conf.transport_conf().has_participant_attr()) {
    part_attr_conf->CopyFrom(global_conf.transport_conf().participant_attr());
  }
  opt.domain_id_gain =
      static_cast<uint16_t>(part_attr_conf->domain_id_gain());
  opt.port_base = static_cast<uint16_t>(part_attr_conf->port_base());
  opt.lease_duration = part_attr_conf->lease_duration();
  opt.announcement_period = part_attr_conf->announcement_period();

  const char* ip_val = ::getenv("CYBER_IP");
  if (ip_val != nullptr) {
    opt.ip = ip_val;
    if (opt.ip.empty()) {
      AERROR << "invalid CYBER_IP (an empty string)";
      return;
    }
  }
  ADEBUG << "cyber ip: " << opt.ip;

  impl_ = dds::CreateDdsParticipant();
  if (impl_ == nullptr || !impl_->Init(opt, listener)) {
    AERROR << "create dds participant failed.";
    impl_.reset();
  }
}

dds::DdsPublisher* Participant::CreatePublisher(
    const std::string& channel_name, const proto::QosProfile& qos) {
  if (shutdown_.load()) {
    return nullptr;
  }
  std::lock_guard<std::mutex> lk(mutex_);
  if (impl_ == nullptr) {
    return nullptr;
  }
  dds::DdsTopicQos topic_qos;
  dds::FillTopicQos(qos, &topic_qos);
  auto pub = impl_->CreatePublisher(channel_name, topic_qos);
  if (pub == nullptr) {
    return nullptr;
  }
  auto* raw = pub.get();
  publishers_.push_back(std::move(pub));
  return raw;
}

dds::DdsSubscriber* Participant::CreateSubscriber(
    const std::string& channel_name, const proto::QosProfile& qos,
    dds::DdsSubListener* listener) {
  if (shutdown_.load()) {
    return nullptr;
  }
  std::lock_guard<std::mutex> lk(mutex_);
  if (impl_ == nullptr) {
    return nullptr;
  }
  dds::DdsTopicQos topic_qos;
  dds::FillTopicQos(qos, &topic_qos);
  auto sub = impl_->CreateSubscriber(channel_name, topic_qos, listener);
  if (sub == nullptr) {
    return nullptr;
  }
  auto* raw = sub.get();
  subscribers_.push_back(std::move(sub));
  return raw;
}

}  // namespace transport
}  // namespace cyber
}  // namespace apollo
