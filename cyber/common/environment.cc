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

#include "cyber/common/environment.h"

#include <dlfcn.h>
#include <unistd.h>

#include <string>

namespace apollo {
namespace cyber {
namespace common {

std::string DefaultWorkRoot() {
  Dl_info info;
  // Anchor on a function compiled into libcyber itself, so dli_fname is
  // always libcyber.so (not the consumer's executable).
  if (dladdr(reinterpret_cast<void*>(&DefaultWorkRoot), &info) == 0 ||
      info.dli_fname == nullptr) {
    return "";
  }

  std::string dir = info.dli_fname;
  // Walk up from libcyber.so's directory until a <dir>/cyber/conf/
  // cyber.pb.conf is found.  Covers <prefix>/lib, multiarch libdirs,
  // build trees inside the source checkout and relocated installs.
  for (int i = 0; i < 8; ++i) {
    std::string::size_type pos = dir.find_last_of('/');
    if (pos == std::string::npos || pos == 0) {
      break;
    }
    dir = dir.substr(0, pos);
    const std::string conf = dir + "/cyber/conf/cyber.pb.conf";
    if (access(conf.c_str(), R_OK) == 0) {
      return dir + "/cyber";
    }
  }
  return "";
}

}  // namespace common
}  // namespace cyber
}  // namespace apollo
