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

#include "cyber/logger/backend/builtin/builtin_backend.h"

namespace apollo {
namespace cyber {
namespace logger {
namespace internal {

std::shared_ptr<LogBackend> CreateDefaultLogBackend(const char* binary_name) {
  (void)binary_name;
  return std::make_shared<BuiltinLogBackend>();
}

}  // namespace internal
}  // namespace logger
}  // namespace cyber
}  // namespace apollo
