// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#pragma once

#define CUBE_PROCTITLE_ERROR -1
#define CUBE_PROCTITLE_OK 0

namespace cubenet {

int cube_init_setproctitle();
void cube_setproctitle(const char *title);

}  // end namespace cubenet
