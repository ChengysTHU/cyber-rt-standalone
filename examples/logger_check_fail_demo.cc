/******************************************************************************
 * CyberRT logger CHECK failure demo: ACHECK(false) must abort after printing
 * "Check failed: ...".  Exit code is 134 (SIGABRT) / non-zero.
 *****************************************************************************/

#include "cyber/cyber.h"

int main(int argc, char** argv) {
  apollo::cyber::Init(argv[0]);
  ACHECK(1 + 1 == 3) << "deliberate failure";
  apollo::cyber::Clear();
  return 0;
}
