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

#include "cyber/transport/dds/backend/cyclonedds/participant_impl.h"

#include <cstring>
#include <utility>

#include "cyber/common/log.h"

namespace apollo {
namespace cyber {
namespace transport {
namespace dds {
namespace cyclonedds {

namespace {

// Maps a proto QosProfile (via DdsTopicQos) onto a CycloneDDS qos object.
void ApplyTopicQos(const DdsTopicQos& qos, dds_qos_t* dds_qos) {
  switch (qos.history) {
    case proto::QosHistoryPolicy::HISTORY_KEEP_LAST:
      dds_qset_history(
          dds_qos, DDS_HISTORY_KEEP_LAST,
          qos.depth > 0 ? static_cast<int32_t>(qos.depth) : 1);
      break;
    case proto::QosHistoryPolicy::HISTORY_KEEP_ALL:
      dds_qset_history(dds_qos, DDS_HISTORY_KEEP_ALL, DDS_LENGTH_UNLIMITED);
      break;
    default:
      break;
  }

  switch (qos.reliability) {
    case proto::QosReliabilityPolicy::RELIABILITY_RELIABLE:
      dds_qset_reliability(dds_qos, DDS_RELIABILITY_RELIABLE, DDS_SECS(1));
      break;
    case proto::QosReliabilityPolicy::RELIABILITY_BEST_EFFORT:
      dds_qset_reliability(dds_qos, DDS_RELIABILITY_BEST_EFFORT, DDS_SECS(1));
      break;
    default:
      break;
  }

  switch (qos.durability) {
    case proto::QosDurabilityPolicy::DURABILITY_TRANSIENT_LOCAL:
      dds_qset_durability(dds_qos, DDS_DURABILITY_TRANSIENT_LOCAL);
      break;
    case proto::QosDurabilityPolicy::DURABILITY_VOLATILE:
      dds_qset_durability(dds_qos, DDS_DURABILITY_VOLATILE);
      break;
    default:
      break;
  }
}

}  // namespace

CycloneDdsPublisher::~CycloneDdsPublisher() {
  if (!shutdown_->load() && writer_ != 0) {
    dds_delete(writer_);
  }
  writer_ = 0;
}

bool CycloneDdsPublisher::Write(const std::string& payload,
                                const DdsMessageInfo& info) {
  if (shutdown_->load() || writer_ == 0) {
    return false;
  }

  apollo_cyber_UnderlayMessage sample;
  memset(&sample, 0, sizeof(sample));
  memcpy(sample.sender_id, info.sender_id.data(), kDdsIdentitySize);
  memcpy(sample.spare_id, info.spare_id.data(), kDdsIdentitySize);
  sample.seq_num = static_cast<int64_t>(info.seq_num);
  sample.timestamp = info.timestamp;
  sample.seq = info.seq;
  sample.data._maximum = static_cast<uint32_t>(payload.size());
  sample.data._length = static_cast<uint32_t>(payload.size());
  sample.data._buffer = reinterpret_cast<uint8_t*>(
      const_cast<char*>(payload.data()));
  sample.data._release = false;

  dds_return_t rc = dds_write(writer_, &sample);
  return rc == DDS_RETCODE_OK;
}

CycloneDdsSubscriber::~CycloneDdsSubscriber() {
  stop_.store(true);
  if (thread_.joinable()) {
    thread_.join();
  }
  if (waitset_ != 0) {
    if (reader_ != 0) {
      dds_waitset_detach(waitset_, reader_);
    }
    dds_delete(waitset_);
  }
  if (!shutdown_->load() && reader_ != 0) {
    dds_delete(reader_);
  }
  reader_ = 0;
  waitset_ = 0;
}

void CycloneDdsSubscriber::PollLoop() {
  while (!stop_.load()) {
    dds_attach_t triggers[1];
    dds_return_t n = dds_waitset_wait(waitset_, triggers, 1, DDS_MSECS(20));
    if (n < 0) {
      AERROR << "dds_waitset_wait failed: " << n;
      break;
    }
    Drain();
  }
}

void CycloneDdsSubscriber::Drain() {
  if (listener_ == nullptr) {
    return;
  }
  // dds_take expects `buf` to be an array of sample pointers. The first
  // element must be NULL so libddsc allocates a reader loan for us; passing
  // uninitialized stack pointers makes it copy samples into garbage
  // addresses. `bufsz` is the byte size of the buffer, `maxs` the maximum
  // number of samples.
  apollo_cyber_UnderlayMessage* buf[16] = {};
  dds_sample_info_t si[16] = {};
  while (!stop_.load()) {
    dds_return_t n = dds_take(reader_, reinterpret_cast<void**>(buf), si,
                              sizeof(buf), 16);
    if (n <= 0) {
      break;
    }
    for (dds_return_t i = 0; i < n; ++i) {
      // Skip dispose/unregister notifications: only valid samples carry data.
      if (!si[i].valid_data) {
        continue;
      }
      DdsMessageInfo info;
      memcpy(info.sender_id.data(), buf[i]->sender_id, kDdsIdentitySize);
      memcpy(info.spare_id.data(), buf[i]->spare_id, kDdsIdentitySize);
      info.seq_num = static_cast<uint64_t>(buf[i]->seq_num);
      info.timestamp = buf[i]->timestamp;
      info.seq = buf[i]->seq;
      info.alive = (si[i].instance_state == DDS_IST_ALIVE);
      std::string payload(
          reinterpret_cast<const char*>(buf[i]->data._buffer),
          buf[i]->data._length);
      listener_->OnMessage(payload, info);
    }
    dds_return_loan(reader_, reinterpret_cast<void**>(buf), n);
  }
}

CycloneDdsParticipant::CycloneDdsParticipant()
    : shutdown_flag_(std::make_shared<std::atomic<bool>>(false)) {}

CycloneDdsParticipant::~CycloneDdsParticipant() { Shutdown(); }

bool CycloneDdsParticipant::Init(const DdsParticipantOptions& opt,
                                 DdsParticipantListener* listener) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (participant_ != 0) {
    return true;
  }

  dds_qos_t* participant_qos = dds_create_qos();
  if (participant_qos == nullptr) {
    AERROR << "dds_create_qos failed";
    return false;
  }
  // CycloneDDS 0.10's public C API has no participant-name QoS; carry the
  // CyberRT participant name ("host+pid") in user data so the builtin
  // participant topic can expose it for topology discovery.
  dds_qset_userdata(participant_qos,
                    reinterpret_cast<void*>(const_cast<char*>(opt.name.data())),
                    opt.name.size());
  participant_ =
      dds_create_participant(static_cast<dds_domainid_t>(opt.domain_id),
                             participant_qos, nullptr);
  dds_delete_qos(participant_qos);
  if (participant_ < 0) {
    AERROR << "dds_create_participant failed: " << participant_;
    participant_ = 0;
    return false;
  }

  publisher_ = dds_create_publisher(participant_, nullptr, nullptr);
  if (publisher_ < 0) {
    AERROR << "dds_create_publisher failed: " << publisher_;
    publisher_ = 0;
    Shutdown();
    return false;
  }

  discovery_listener_ = listener;
  // Note: CycloneDDS 0.10 (Ubuntu deb) has no participant-discovery listener
  // in its C API, and reading the DcpsParticipant builtin topic crashes this
  // libddsc build. Participant discovery is therefore not delivered on this
  // backend; topology Join/Leave of nodes/channels/services still works via
  // the ChangeMsg pub/sub below.
  return true;
}

std::unique_ptr<DdsPublisher> CycloneDdsParticipant::CreatePublisher(
    const std::string& channel, const DdsTopicQos& qos) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (shutdown_flag_->load() || participant_ == 0 || publisher_ == 0) {
    return nullptr;
  }

  dds_qos_t* topic_qos = dds_create_qos();
  ApplyTopicQos(qos, topic_qos);
  dds_entity_t topic = dds_create_topic(
      participant_, &apollo_cyber_UnderlayMessage_desc, channel.c_str(),
      topic_qos, nullptr);
  dds_entity_t writer =
      topic < 0 ? topic : dds_create_writer(publisher_, topic, topic_qos,
                                            nullptr);
  dds_delete_qos(topic_qos);
  if (topic >= 0) {
    dds_delete(topic);
  }
  if (writer < 0) {
    AERROR << "create writer failed: " << writer;
    return nullptr;
  }
  return std::make_unique<CycloneDdsPublisher>(writer, shutdown_flag_);
}

std::unique_ptr<DdsSubscriber> CycloneDdsParticipant::CreateSubscriber(
    const std::string& channel, const DdsTopicQos& qos,
    DdsSubListener* listener) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (shutdown_flag_->load() || participant_ == 0 || listener == nullptr) {
    return nullptr;
  }

  dds_qos_t* topic_qos = dds_create_qos();
  ApplyTopicQos(qos, topic_qos);
  dds_entity_t topic = dds_create_topic(
      participant_, &apollo_cyber_UnderlayMessage_desc, channel.c_str(),
      topic_qos, nullptr);

  dds_entity_t reader = dds_create_reader(participant_, topic, topic_qos,
                                          nullptr);
  dds_delete_qos(topic_qos);
  if (topic >= 0) {
    dds_delete(topic);
  }
  if (reader < 0) {
    AERROR << "create reader failed: " << reader;
    return nullptr;
  }
  dds_entity_t waitset = dds_create_waitset(participant_);
  if (waitset < 0) {
    AERROR << "create waitset failed: " << waitset;
    dds_delete(reader);
    return nullptr;
  }
  dds_return_t rc = dds_waitset_attach(waitset, reader, 0);
  if (rc != DDS_RETCODE_OK) {
    AERROR << "dds_waitset_attach failed: " << rc;
    dds_delete(waitset);
    dds_delete(reader);
    return nullptr;
  }
  return std::make_unique<CycloneDdsSubscriber>(reader, waitset, listener,
                                                shutdown_flag_);
}

void CycloneDdsParticipant::Shutdown() {
  if (shutdown_flag_->exchange(true)) {
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (publisher_ != 0) {
    dds_delete(publisher_);
    publisher_ = 0;
  }
  if (participant_ != 0) {
    dds_delete(participant_);
    participant_ = 0;
  }
  discovery_listener_ = nullptr;
}

}  // namespace cyclonedds
}  // namespace dds
}  // namespace transport
}  // namespace cyber
}  // namespace apollo
