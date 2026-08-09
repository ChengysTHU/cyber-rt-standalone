/******************************************************************************
 * CyberRT standalone demo: async task + timer.
 *
 * Run:
 *   export CYBER_PATH=/path/to/cyberrt/cyber
 *   ./task_timer_demo
 *****************************************************************************/

#include <chrono>
#include <cstdint>
#include <functional>

#include "cyber/cyber.h"
#include "cyber/task/task.h"
#include "cyber/timer/timer.h"

int main(int argc, char** argv) {
  apollo::cyber::Init(argv[0]);

  auto future = apollo::cyber::Async([]() -> int {
    AINFO << "[task] running on scheduler";
    return 42;
  });

  uint32_t timer_ticks = 0;
  apollo::cyber::Timer timer(
      100, [&timer_ticks]() { ++timer_ticks; }, false);
  timer.Start();

  apollo::cyber::SleepFor(std::chrono::seconds(1));
  timer.Stop();

  int task_result = future.get();
  AINFO << "[task] result: " << task_result;
  AINFO << "[timer] ticks in 1s: " << timer_ticks;
  apollo::cyber::Clear();

  return (task_result == 42 && timer_ticks >= 5) ? 0 : 1;
}
