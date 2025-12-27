// Author: Meng

#include "global.h"

int g_signo                    = 0;
volatile sig_atomic_t g_canjmp = 0;
sigjmp_buf g_jmpBuf;

namespace global {
const char *Global::kJointDebuggingFlag = "JointDebugging";
}
