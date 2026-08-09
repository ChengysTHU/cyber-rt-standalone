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

#ifndef CYBER_COMMON_THREAD_H_
#define CYBER_COMMON_THREAD_H_

#include <pthread.h>

#include <exception>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

#ifndef CYBERRT_THREAD_STACK_SIZE
// Default worker thread stack size in bytes.  Set by CMake
// (CYBERRT_THREAD_STACK_SIZE); the fallback matches glibc's 8 MiB default.
#define CYBERRT_THREAD_STACK_SIZE (8 * 1024 * 1024)
#endif

namespace apollo {
namespace cyber {
namespace common {

// Minimal std::thread-like wrapper that lets the core set the native thread
// stack size explicitly.  musl's default pthread stack is only 128 KiB while
// glibc uses 8 MiB; CyberRT's coroutine "main side" (scheduler loop, DDS
// callbacks, protobuf, logging) runs on the worker thread's native stack, so
// a too-small default overflows and crashes on musl.
class Thread {
 public:
  Thread() = default;

  template <typename F, typename... Args,
            typename = std::enable_if_t<
                !std::is_same_v<std::decay_t<F>, Thread>>>
  explicit Thread(std::size_t stack_size, F&& f, Args&&... args)
      : joinable_(true) {
    auto fn = std::bind(std::forward<F>(f), std::forward<Args>(args)...);
    auto* holder = new std::function<void()>(std::move(fn));
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    if (stack_size > 0) {
      pthread_attr_setstacksize(&attr, stack_size);
    }
    int rc = pthread_create(
        &handle_, &attr,
        [](void* p) -> void* {
          std::unique_ptr<std::function<void()>> fn(
              static_cast<std::function<void()>*>(p));
          (*fn)();
          return nullptr;
        },
        holder);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
      joinable_ = false;
      delete holder;
    }
  }

  Thread(const Thread&) = delete;
  Thread& operator=(const Thread&) = delete;

  Thread(Thread&& other) noexcept
      : handle_(other.handle_), joinable_(other.joinable_) {
    other.joinable_ = false;
  }

  Thread& operator=(Thread&& other) noexcept {
    if (this != &other) {
      if (joinable_) {
        std::terminate();
      }
      handle_ = other.handle_;
      joinable_ = other.joinable_;
      other.joinable_ = false;
    }
    return *this;
  }

  ~Thread() {
    if (joinable_) {
      std::terminate();
    }
  }

  bool joinable() const noexcept { return joinable_; }

  void join() {
    pthread_join(handle_, nullptr);
    joinable_ = false;
  }

  pthread_t native_handle() noexcept { return handle_; }

 private:
  pthread_t handle_{};
  bool joinable_ = false;
};

}  // namespace common
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_COMMON_THREAD_H_
