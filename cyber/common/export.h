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

#ifndef CYBER_COMMON_EXPORT_H_
#define CYBER_COMMON_EXPORT_H_

// Public CyberRT API visibility macro.
//
// libcyber is compiled with -fvisibility=hidden, so only symbols carrying
// CYBER_API are visible to consumers: public classes (which also exports
// their RTTI/vtable), non-template functions declared in public headers and
// defined in libcyber, and polymorphic base classes used across the plugin
// boundary (ComponentBase, ReaderBase/WriterBase, LogSink, ...).
//
// Templates and inline functions are instantiated in the consumer's own
// translation unit and do not need the annotation.  Generated protobuf
// classes live in libcyber_proto (default visibility) and are also exempt.
//
// The Windows branch is a placeholder; the supported targets are Linux
// x86_64 and aarch64.
#if defined(_WIN32) || defined(__CYGWIN__)
#define CYBER_API
#else
#define CYBER_API __attribute__((visibility("default")))
#endif

#endif  // CYBER_COMMON_EXPORT_H_
