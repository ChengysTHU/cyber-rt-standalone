/******************************************************************************
 * CyberRT standalone demo: coroutine context switching.
 *
 * Creates several coroutines and drives them manually from the main thread:
 * each Resume() switches into a coroutine, each Yield() switches back to the
 * main stack.  The demo counts the switches and verifies every coroutine ran
 * its full yield budget, exercising MakeContext/ctx_swap/CRoutine under the
 * current libc (glibc or musl).
 *****************************************************************************/

#include <atomic>
#include <cstdio>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "cyber/cyber.h"
#include "cyber/croutine/croutine.h"

using apollo::cyber::croutine::CRoutine;
using apollo::cyber::croutine::RoutineState;

int main(int argc, char** argv) {
  if (!apollo::cyber::Init(argv[0])) {
    std::cerr << "[coroutine_demo] cyber Init failed" << std::endl;
    return 2;
  }

  constexpr int kRoutines = 8;
  constexpr int kYieldsEach = 1000;
  std::atomic<int> switches{0};
  std::vector<std::shared_ptr<CRoutine>> routines;

  for (int i = 0; i < kRoutines; ++i) {
    auto routine = std::make_shared<CRoutine>([i, &switches] {
      for (int j = 0; j < kYieldsEach; ++j) {
        CRoutine::Yield();  // switch back to the main stack
        switches.fetch_add(1, std::memory_order_relaxed);
      }
    });
    routine->set_name("coro_" + std::to_string(i));
    routines.push_back(std::move(routine));
  }

  // Drive the coroutines round-robin from the main thread.
  int rounds = 0;
  bool done = false;
  while (!done) {
    done = true;
    for (auto& routine : routines) {
      if (routine->state() == RoutineState::READY) {
        done = false;
        routine->Resume();
      }
    }
    ++rounds;
    if (rounds > kYieldsEach + 16) {
      std::fprintf(stderr, "[coroutine_demo] safety valve hit\n");
      break;
    }
  }

  const int expected = kRoutines * kYieldsEach;
  std::printf("[coroutine_demo] %d coroutines x %d yields, %d context "
              "switches in %d rounds\n",
              kRoutines, kYieldsEach, switches.load(), rounds);

  apollo::cyber::Clear();
  return switches.load() == expected ? 0 : 1;
}
