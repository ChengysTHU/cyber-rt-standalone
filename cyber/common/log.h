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

/**
 * @log
 */

#ifndef CYBER_COMMON_LOG_H_
#define CYBER_COMMON_LOG_H_

#include <cstdarg>
#include <string>

#include "cyber/binary.h"
#include "cyber/logger/log_message.h"

#define LEFT_BRACKET "["
#define RIGHT_BRACKET "]"

#ifndef MODULE_NAME
#define MODULE_NAME apollo::cyber::binary::GetName().c_str()
#endif

#define ADEBUG_MODULE(module)                                              \
  if (::apollo::cyber::logger::VLogEnabled(4))                             \
    ::apollo::cyber::logger::LogMessage(                                   \
        ::apollo::cyber::logger::LogLevel::DEBUG, __FILE__, __LINE__)      \
        .stream()                                                          \
        << LEFT_BRACKET << module << RIGHT_BRACKET << "[DEBUG] "
#define ADEBUG ADEBUG_MODULE(MODULE_NAME)
#define AINFO ALOG_MODULE(MODULE_NAME, INFO)
#define AWARN ALOG_MODULE(MODULE_NAME, WARN)
#define AERROR ALOG_MODULE(MODULE_NAME, ERROR)
#define AFATAL ALOG_MODULE(MODULE_NAME, FATAL)

#ifndef ALOG_MODULE_STREAM
#define ALOG_MODULE_STREAM(log_severity) ALOG_MODULE_STREAM_##log_severity
#endif

#ifndef ALOG_MODULE
#define ALOG_MODULE(module, log_severity) \
  ALOG_MODULE_STREAM(log_severity)(module)
#endif

#define ALOG_MODULE_STREAM_INFO(module)                              \
  ::apollo::cyber::logger::LogMessage(                               \
      ::apollo::cyber::logger::LogLevel::INFO, __FILE__, __LINE__)   \
      .stream()                                                      \
      << LEFT_BRACKET << module << RIGHT_BRACKET

#define ALOG_MODULE_STREAM_WARN(module)                              \
  ::apollo::cyber::logger::LogMessage(                               \
      ::apollo::cyber::logger::LogLevel::WARN, __FILE__, __LINE__)   \
      .stream()                                                      \
      << LEFT_BRACKET << module << RIGHT_BRACKET

#define ALOG_MODULE_STREAM_ERROR(module)                             \
  ::apollo::cyber::logger::LogMessage(                               \
      ::apollo::cyber::logger::LogLevel::ERROR, __FILE__, __LINE__)  \
      .stream()                                                      \
      << LEFT_BRACKET << module << RIGHT_BRACKET

#define ALOG_MODULE_STREAM_FATAL(module)                             \
  ::apollo::cyber::logger::LogMessage(                               \
      ::apollo::cyber::logger::LogLevel::FATAL, __FILE__, __LINE__)  \
      .stream()                                                      \
      << LEFT_BRACKET << module << RIGHT_BRACKET

#define AINFO_IF(cond) ALOG_IF(INFO, cond, MODULE_NAME)
#define AWARN_IF(cond) ALOG_IF(WARN, cond, MODULE_NAME)
#define AERROR_IF(cond) ALOG_IF(ERROR, cond, MODULE_NAME)
#define AFATAL_IF(cond) ALOG_IF(FATAL, cond, MODULE_NAME)
#define ALOG_IF(severity, cond, module)                         \
  static_cast<void>(0),                                         \
      !(cond) ? (void)0                                         \
              : ::apollo::cyber::logger::LogMessageVoidify() &  \
                    ALOG_MODULE(module, severity)

// ACHECK is CyberRT's own CHECK: it expands to a FATAL stream carrying the
// same "Check failed: <expr> [module]" prefix glog used (module after the
// expression, matching the old `CHECK(cond) << "[" << module << "]"`).
// The generic CHECK family (CHECK/CHECK_EQ/CHECK_NOTNULL) is reintroduced in
// the final de-glog stage, once no translation unit includes glog headers.
#define ACHECK(cond)                                             \
  static_cast<void>(0),                                          \
      (cond) ? (void)0                                           \
             : ::apollo::cyber::logger::LogMessageVoidify() &    \
                   ::apollo::cyber::logger::LogMessage(          \
                       ::apollo::cyber::logger::LogLevel::FATAL, \
                       __FILE__, __LINE__)                       \
                       .stream()                                 \
                   << "Check failed: " #cond " "                 \
                   << LEFT_BRACKET << MODULE_NAME << RIGHT_BRACKET

#define CYBER_LOG_EVERY_N(severity, freq)                                   \
  static ::apollo::cyber::logger::internal::EveryNCounter                   \
      cyber_every_n_counter_##__LINE__(freq);                               \
  if (cyber_every_n_counter_##__LINE__.ShouldLog())                         \
    ALOG_MODULE(MODULE_NAME, severity)

#define AINFO_EVERY(freq) CYBER_LOG_EVERY_N(INFO, freq)
#define AWARN_EVERY(freq) CYBER_LOG_EVERY_N(WARN, freq)
#define AERROR_EVERY(freq) CYBER_LOG_EVERY_N(ERROR, freq)

#if !defined(RETURN_IF_NULL)
#define RETURN_IF_NULL(ptr)          \
  if (ptr == nullptr) {              \
    AWARN << #ptr << " is nullptr."; \
    return;                          \
  }
#endif

#if !defined(RETURN_VAL_IF_NULL)
#define RETURN_VAL_IF_NULL(ptr, val) \
  if (ptr == nullptr) {              \
    AWARN << #ptr << " is nullptr."; \
    return val;                      \
  }
#endif

#if !defined(RETURN_IF)
#define RETURN_IF(condition)           \
  if (condition) {                     \
    AWARN << #condition << " is met."; \
    return;                            \
  }
#endif

#if !defined(RETURN_VAL_IF)
#define RETURN_VAL_IF(condition, val)  \
  if (condition) {                     \
    AWARN << #condition << " is met."; \
    return val;                        \
  }
#endif

#if !defined(_RETURN_VAL_IF_NULL2__)
#define _RETURN_VAL_IF_NULL2__
#define RETURN_VAL_IF_NULL2(ptr, val) \
  if (ptr == nullptr) {               \
    return (val);                     \
  }
#endif

#if !defined(_RETURN_VAL_IF2__)
#define _RETURN_VAL_IF2__
#define RETURN_VAL_IF2(condition, val) \
  if (condition) {                     \
    return (val);                      \
  }
#endif

#if !defined(_RETURN_IF2__)
#define _RETURN_IF2__
#define RETURN_IF2(condition) \
  if (condition) {            \
    return;                   \
  }
#endif

#endif  // CYBER_COMMON_LOG_H_
