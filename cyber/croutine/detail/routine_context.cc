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

#include "cyber/croutine/detail/routine_context.h"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <sys/mman.h>
#include <unistd.h>

namespace apollo {
namespace cyber {
namespace croutine {

namespace {

// Guard-page registry for the SIGSEGV handler.  Written under a mutex at
// coroutine creation/destruction; read lock-free in the handler (a torn read
// at worst reports "outside guard pages", never crashes).
constexpr size_t kMaxGuardPages = 256;
struct GuardRange {
  uintptr_t begin;
  uintptr_t end;
};
std::atomic<size_t> g_guard_count{0};
GuardRange g_guard_pages[kMaxGuardPages];
std::mutex g_guard_mutex;

bool IsGuardPage(void* addr) {
  const uintptr_t a = reinterpret_cast<uintptr_t>(addr);
  const size_t n = g_guard_count.load(std::memory_order_acquire);
  for (size_t i = 0; i < n && i < kMaxGuardPages; ++i) {
    if (a >= g_guard_pages[i].begin && a < g_guard_pages[i].end) {
      return true;
    }
  }
  return false;
}

// Runs on a dedicated alternate signal stack, so a blown coroutine stack
// cannot prevent the handler itself from executing.  Only async-signal-safe
// calls are used (raw write(); the regular logger is NOT safe here).
void StackOverflowHandler(int sig, siginfo_t* info, void*) {
  void* addr = info->si_addr;
  const bool guard = IsGuardPage(addr);
  char buf[192];
  int n = snprintf(buf, sizeof(buf),
                   "SIGSEGV at %p: %s\n", addr,
                   guard ? "coroutine stack overflow (guard page hit)"
                         : "fault outside coroutine guard pages");
  if (n > 0) {
    write(STDERR_FILENO, buf, static_cast<size_t>(n));
  }
  // Re-raise with the default handler so a core dump is still produced.
  signal(SIGSEGV, SIG_DFL);
  raise(SIGSEGV);
  _exit(128 + sig);
}

void InstallStackOverflowHandler() {
  static std::once_flag flag;
  std::call_once(flag, []() {
    static char* alt_stack = static_cast<char*>(
        mmap(nullptr, 64 * 1024, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (alt_stack != MAP_FAILED) {
      stack_t ss;
      memset(&ss, 0, sizeof(ss));
      ss.ss_sp = alt_stack;
      ss.ss_size = 64 * 1024;
      sigaltstack(&ss, nullptr);
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = StackOverflowHandler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, nullptr);
  });
}

void RegisterGuardPage(void* base, size_t page_size) {
  std::lock_guard<std::mutex> lock(g_guard_mutex);
  const size_t n = g_guard_count.load(std::memory_order_relaxed);
  if (n < kMaxGuardPages) {
    g_guard_pages[n] = {reinterpret_cast<uintptr_t>(base),
                        reinterpret_cast<uintptr_t>(base) + page_size};
    g_guard_count.fetch_add(1, std::memory_order_release);
  }
}

void UnregisterGuardPage(void* base) {
  std::lock_guard<std::mutex> lock(g_guard_mutex);
  const uintptr_t b = reinterpret_cast<uintptr_t>(base);
  const size_t n = g_guard_count.load(std::memory_order_relaxed);
  for (size_t i = 0; i < n; ++i) {
    if (g_guard_pages[i].begin == b) {
      g_guard_pages[i] = g_guard_pages[n - 1];
      g_guard_count.fetch_sub(1, std::memory_order_release);
      break;
    }
  }
}

}  // namespace

RoutineContext::RoutineContext() {
  const long page = sysconf(_SC_PAGESIZE);
  const size_t page_size = page > 0 ? static_cast<size_t>(page) : 4096;
  map_size_ = STACK_SIZE + page_size;
  map_base_ = mmap(nullptr, map_size_, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (map_base_ == MAP_FAILED) {
    AWARN << "mmap coroutine stack failed, fall back to heap allocation";
    map_base_ = nullptr;
    stack_ = new char[STACK_SIZE];
    return;
  }
  // Guard page at the low end: overflow writes below Stack() hit it and
  // fault instead of corrupting adjacent heap.
  if (mprotect(map_base_, page_size, PROT_NONE) != 0) {
    AWARN << "mprotect coroutine stack guard page failed";
  }
  stack_ = static_cast<char*>(map_base_) + page_size;
  InstallStackOverflowHandler();
  RegisterGuardPage(map_base_, page_size);
}

RoutineContext::~RoutineContext() {
  if (map_base_ != nullptr) {
    UnregisterGuardPage(map_base_);
    munmap(map_base_, map_size_);
  } else {
    delete[] stack_;
  }
}

//  The stack layout looks as follows:
//
//              +------------------+
//              |      Reserved    |
//              +------------------+
//              |  Return Address  |   f1
//              +------------------+
//              |        RDI       |   arg
//              +------------------+
//              |        R12       |
//              +------------------+
//              |        R13       |
//              +------------------+
//              |        ...       |
//              +------------------+
// ctx->sp  =>  |        RBP       |
//              +------------------+
void MakeContext(const func &f1, const void *arg, RoutineContext *ctx) {
  char* const top = ctx->Stack() + STACK_SIZE;
  ctx->sp = top - 2 * sizeof(void *) - REGISTERS_SIZE;
  std::memset(ctx->sp, 0, REGISTERS_SIZE);
#ifdef __aarch64__
  char *sp = top - sizeof(void *);
#else
  char *sp = top - 2 * sizeof(void *);
#endif
  *reinterpret_cast<void **>(sp) = reinterpret_cast<void *>(f1);
  sp -= sizeof(void *);
  *reinterpret_cast<void **>(sp) = const_cast<void *>(arg);
}

}  // namespace croutine
}  // namespace cyber
}  // namespace apollo
