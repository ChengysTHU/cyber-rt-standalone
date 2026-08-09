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

#ifndef CYBER_COMMON_ENVIRONMENT_H_
#define CYBER_COMMON_ENVIRONMENT_H_

#include <cassert>
#include <cstdlib>
#include <string>

#include "cyber/common/export.h"
#include "cyber/common/log.h"

namespace apollo {
namespace cyber {
namespace common {

inline std::string GetEnv(const std::string& var_name,
                          const std::string& default_value = "") {
  const char* var = std::getenv(var_name.c_str());
  if (var == nullptr) {
    AWARN << "Environment variable [" << var_name << "] not set, fallback to "
          << default_value;
    return default_value;
  }
  return std::string(var);
}

// Defined in environment.cc (inside libcyber).  Uses dladdr to locate
// <prefix>/cyber from libcyber.so's own path, so installed packages (and
// build trees inside the source checkout) get a working default without
// CYBER_PATH or a baked-in path.
CYBER_API std::string DefaultWorkRoot();

inline const std::string WorkRoot() {
  // 1) explicit override
  const char* env = std::getenv("CYBER_PATH");
  if (env != nullptr && *env != '\0') {
    return std::string(env);
  }

  // 2) relocatable default derived from libcyber.so
  std::string work_root = DefaultWorkRoot();
  if (!work_root.empty()) {
    return work_root;
  }

#if defined(CYBERRT_DEFAULT_WORK_ROOT)
  // 3) optional compile-time fallback (set by CMake)
  work_root = CYBERRT_DEFAULT_WORK_ROOT;
  if (!work_root.empty()) {
    return work_root;
  }
#endif

  // 4) Apollo-compatible last resort
  return "/apollo/cyber";
}

}  // namespace common
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_COMMON_ENVIRONMENT_H_
