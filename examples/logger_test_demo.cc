/******************************************************************************
 * CyberRT logger macro layer regression demo.
 *
 * Exercises every macro shape so the de-glog refactor can be verified by
 * diffing normalized log output between stages:
 *   sed -E 's/^[IWEF][0-9]{8} [0-9:.]+ [0-9]+ //'
 *
 * Run with --v=4 to also emit the ADEBUG lines.
 *****************************************************************************/

#include <chrono>

#include "cyber/cyber.h"

int main(int argc, char** argv) {
  apollo::cyber::Init(argv[0]);

  AINFO << "plain info message";
  AWARN << "plain warn message";
  AERROR << "plain error message";

  AINFO_IF(true) << "info-if true";
  AINFO_IF(false) << "info-if false (must not appear)";
  AWARN_IF(1 == 1) << "warn-if true";

  for (int i = 0; i < 25; ++i) {
    AINFO_EVERY(5) << "every-5 hit " << i;
  }

  for (int i = 0; i < 3; ++i) {
    ADEBUG << "debug message " << i;
  }

  ACHECK(1 + 1 == 2) << "math still works";

  apollo::cyber::SleepFor(std::chrono::milliseconds(50));
  apollo::cyber::Clear();
  return 0;
}
