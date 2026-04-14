// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_UTILS_CRASHDUMP_H_
#define CUBE_NET_UTILS_CRASHDUMP_H_

#include <signal.h>

namespace cubenet {

void SetUpCrashHandler();
void SetUpUncaughtExceptionHandler();
bool InitCrashDump();
bool DumpCrash(int sig_num, siginfo_t* sig, void* ctx);

}  // namespace cubenet
#endif  // CUBE_NET_UTILS_CRASHDUMP_H_
