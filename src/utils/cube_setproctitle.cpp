// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#include "include/cubenet/utils/cube_setproctitle.h"

#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/*
 * To change the process title in Linux and Solaris we have to set argv[1]
 * to NULL and to copy the title to the same place where the argv[0] points to.
 * However, argv[0] may be too small to hold a new title.  Fortunately, Linux
 * and Solaris store argv[] and environ[] one after another.  So we should
 * ensure that is the continuous memory and then we allocate the new memory
 * for environ[] and copy it.  After this we could use the memory starting
 * from argv[0] for our process title.
 */

extern char **environ;
extern char **cube_os_argv;

static char *cube_os_argv_last;

namespace cubenet {

int cube_init_setproctitle() {
    char *p;
    int i = 0;
    uint32_t size = 0;

    for (i = 0; environ[i]; i++) {
        size += strlen(environ[i]) + 1;
    }

    p = reinterpret_cast<char *>(malloc(size));
    if (p == NULL) {
        return CUBE_PROCTITLE_ERROR;
    }

    cube_os_argv_last = cube_os_argv[0];

    for (i = 0; cube_os_argv[i]; i++) {
        if (cube_os_argv_last == cube_os_argv[i]) {
            cube_os_argv_last = cube_os_argv[i] + strlen(cube_os_argv[i]) + 1;
        }
    }

    for (i = 0; environ[i]; i++) {
        if (cube_os_argv_last == environ[i]) {
            size = strlen(environ[i]) + 1;
            cube_os_argv_last = environ[i] + size;

            memcpy(p, environ[i], size);
            environ[i] = reinterpret_cast<char *>(p);
            p += size;
        }
    }

    --cube_os_argv_last;

    return CUBE_PROCTITLE_OK;
}

void cube_setproctitle(const char *title) {
    cube_os_argv[1] = NULL;
    char new_title[1024];
    bzero(new_title, sizeof(new_title));
    snprintf(new_title, sizeof(new_title), "%s", title);

    strncpy(cube_os_argv[0], new_title, cube_os_argv_last - cube_os_argv[0]);
}

}  // namespace cubenet
