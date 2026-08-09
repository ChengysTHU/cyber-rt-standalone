/******************************************************************************
 * Copyright 2024 The Apollo Authors. All Rights Reserved.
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

#include "cyber/statistics/statistics.h"

#if defined(CYBERRT_USE_REAL_BVAR)
#include <bvar/bvar.h>
#else
#include "third_party/var/bvar/bvar.h"
#endif

namespace apollo {
namespace cyber {
namespace statistics {

Statistics::Statistics() {}

bool Statistics::RegisterChanVar(const proto::RoleAttributes& role_attr) {
  if (latency_map_.find(GetProcLatencyKey(role_attr)) != latency_map_.end()) {
    AERROR << "Failed to create proc latency var: "
             "reader with the same channel already exists.";
    return false;
  }

  if (latency_map_.find(GetTranLatencyKey(role_attr)) != latency_map_.end()) {
    AERROR << "Failed to create tran latency var: "
             "reader with the same channel already exists.";
    return false;
  }

  if (latency_map_.find(GetCyberLatencyKey(role_attr)) != latency_map_.end()) {
    AERROR << "Failed to create cyber latency var: "
             "reader with the same channel already exists.";
    return false;
  }

  latency_map_[GetProcLatencyKey(role_attr)] =
          std::make_shared<::bvar::LatencyRecorder>(
                  role_attr.node_name() + "-"
                  + role_attr.channel_name(), "proc");
  if (role_attr.channel_name() != TIMER_COMPONENT_CHAN_NAME) {
    latency_map_[GetTranLatencyKey(role_attr)] =
          std::make_shared<::bvar::LatencyRecorder>(
                  role_attr.node_name() + "-" +
                  role_attr.channel_name(), "tran");
    latency_map_[GetCyberLatencyKey(role_attr)] =
          std::make_shared<::bvar::LatencyRecorder>(
                  role_attr.node_name() + "-" +
                  role_attr.channel_name(), "cyber");
    status_map_[GetStartProcessStatusKey(role_attr)] =
          std::make_shared<::bvar::Status<uint64_t>>(
                  role_attr.node_name() + "-" +
                  role_attr.channel_name() + "-process", 0);
    status_map_[GetTotalMsgsStatusKey(role_attr)] =
          std::make_shared<::bvar::Status<uint64_t>>(
                  role_attr.node_name() + "-" +
                  role_attr.channel_name() + "-total-msgs-nums", 0);
    adder_map_[GetTotalRecvStatusKey(role_attr)] =
          std::make_shared<::bvar::Adder<int32_t>>(
                  role_attr.node_name() +
                  "-" + role_attr.channel_name() + "-recv-msgs-nums");
  }
  return true;
}

bool Statistics::CreateSpan(std::string name, uint64_t min_ns) {
  if (cyber_unlikely(span_handlers_.find(name) != span_handlers_.end())) {
    AERROR << "span handler " << name << "has been created!";
    return false;
  }
  auto handler = std::make_shared<SpanHandler>();
  handler->name = name;
  handler->span_trace_node =
          std::make_shared<::bvar::LatencyRecorder>(name, "user", 1200);
  handler->min_ns = min_ns;

  span_handlers_[name] = std::move(handler);
  return true;
}

VarHandle Statistics::CreateAdder(const proto::RoleAttributes& role_attr) {
  std::string expose_name =
      role_attr.node_name() + "-" + role_attr.channel_name();
  return std::make_shared<::bvar::Adder<int32_t>>(expose_name);
}

void Statistics::AddCount(VarHandle var, int64_t val) {
  if (var == nullptr) {
    return;
  }
  auto* adder = static_cast<::bvar::Adder<int32_t>*>(var.get());
  *adder << static_cast<int32_t>(val);
}

int32_t Statistics::GetCount(VarHandle var) {
  if (var == nullptr) {
    return 0;
  }
  auto* adder = static_cast<::bvar::Adder<int32_t>*>(var.get());
  return adder->get_value();
}

bool Statistics::SetProcStatus(const proto::RoleAttributes& role_attr,
                               uint64_t val) {
  if (disable_chan_var_) {
    return true;
  }
  if (role_attr.channel_name() == TIMER_COMPONENT_CHAN_NAME) {
    return true;
  }
  auto var_ptr = GetProcStatusVar(role_attr);
  if (var_ptr != nullptr) {
    auto* status = static_cast<::bvar::Status<uint64_t>*>(var_ptr.get());
    status->set_value(val);
    return true;
  }
  return false;
}

bool Statistics::GetProcStatus(const proto::RoleAttributes& role_attr,
                               uint64_t* val) {
  if (disable_chan_var_) {
    *val = 0;
    return true;
  }
  if (role_attr.channel_name() == TIMER_COMPONENT_CHAN_NAME) {
    return false;
  }
  auto var_ptr = GetProcStatusVar(role_attr);
  if (var_ptr != nullptr) {
    auto* status = static_cast<::bvar::Status<uint64_t>*>(var_ptr.get());
    *val = status->get_value();
    return true;
  }
  return false;
}

bool Statistics::SetTotalMsgsStatus(const proto::RoleAttributes& role_attr,
                                    int32_t val) {
  if (disable_chan_var_) {
    return true;
  }
  if (role_attr.channel_name() == TIMER_COMPONENT_CHAN_NAME) {
    return true;
  }
  auto var_ptr = GetTotalMsgsStatusVar(role_attr);
  if (var_ptr != nullptr) {
    auto* status = static_cast<::bvar::Status<uint64_t>*>(var_ptr.get());
    status->set_value(static_cast<uint64_t>(val));
    return true;
  }
  return false;
}

bool Statistics::AddRecvCount(const proto::RoleAttributes& role_attr,
                              int total_msg_val) {
  if (disable_chan_var_) {
    return true;
  }
  if (role_attr.channel_name() == TIMER_COMPONENT_CHAN_NAME) {
    return true;
  }

  auto var_ptr = GetAdderVar(role_attr);
  if (var_ptr == nullptr) {
    return true;
  }

  auto* adder = static_cast<::bvar::Adder<int32_t>*>(var_ptr.get());
  if cyber_unlikely(first_recv_) {
    *adder << total_msg_val;
    first_recv_ = false;
    return true;
  }

  *adder << 1;

  return true;
}

VarHandle Statistics::GetChanProcVar(
                    const proto::RoleAttributes& role_attr) {
  auto v = latency_map_.find(GetProcLatencyKey(role_attr));
  if (v == latency_map_.end()) {
    return nullptr;
  }
  return v->second;
}

VarHandle Statistics::GetChanTranVar(
                    const proto::RoleAttributes& role_attr) {
  auto v = latency_map_.find(GetTranLatencyKey(role_attr));
  if (v == latency_map_.end()) {
    return nullptr;
  }
  return v->second;
}

VarHandle Statistics::GetChanCyberVar(
                    const proto::RoleAttributes& role_attr) {
  auto v = latency_map_.find(GetCyberLatencyKey(role_attr));
  if (v == latency_map_.end()) {
    return nullptr;
  }
  return v->second;
}

VarHandle Statistics::GetProcStatusVar(
                      const proto::RoleAttributes& role_attr) {
  auto v = status_map_.find(GetStartProcessStatusKey(role_attr));
  if (v == status_map_.end()) {
    return nullptr;
  }
  return v->second;
}

VarHandle Statistics::GetTotalMsgsStatusVar(
                      const proto::RoleAttributes& role_attr) {
  auto v = status_map_.find(GetTotalMsgsStatusKey(role_attr));
  if (v == status_map_.end()) {
    return nullptr;
  }
  return v->second;
}

VarHandle Statistics::GetAdderVar(
                      const proto::RoleAttributes& role_attr) {
  auto v = adder_map_.find(GetTotalRecvStatusKey(role_attr));
  if (v == adder_map_.end()) {
    return nullptr;
  }
  return v->second;
}

bool Statistics::AddLatencySample(VarHandle var, uint64_t sample) {
  if (var == nullptr) {
    return false;
  }
  auto* recorder = static_cast<::bvar::LatencyRecorder*>(var.get());
  *recorder << sample;
  return true;
}

}  // namespace statistics
}  // namespace cyber
}  // namespace apollo
