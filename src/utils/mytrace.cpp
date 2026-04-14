// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/mytrace.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

int mytrace_marker_fd = -1;

#ifdef ENABLE_TRACE
void mytrace_setup() {
    mytrace_marker_fd = open("/sys/kernel/debug/tracing/trace_marker", O_WRONLY);
    if (mytrace_marker_fd == -1) {
        printf("Error opening trace file: %s (%d)\n", strerror(errno), errno);
    }
}
#else
void mytrace_setup() {}
#endif

#ifdef __cplusplus
}
#endif

