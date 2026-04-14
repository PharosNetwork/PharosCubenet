// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_UTILS_MYTRACE_H_
#define CUBE_NET_UTILS_MYTRACE_H_

#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#ifdef __cplusplus
extern "C" {
#endif

void mytrace_setup();
extern int mytrace_marker_fd;
#ifdef ENABLE_TRACE

#define MAX_TRACE_HEAD 128
#define MYTRACE_MESSAGE_LENGTH 512

#define MYTRACE_INIT() mytrace_init()
static inline void mytrace_init() { mytrace_setup(); }
#define MYTRACE_BEGIN(name) mytrace_begin(name)
static inline void mytrace_begin(const char* name) {
    char buf[MYTRACE_MESSAGE_LENGTH];
    size_t len = 0;
    if (mytrace_marker_fd == -1) {
        return;
    }
    len = snprintf(buf, MYTRACE_MESSAGE_LENGTH, "B|%d|%s", getpid(), name);
    write(mytrace_marker_fd, buf, len > MYTRACE_MESSAGE_LENGTH ? MYTRACE_MESSAGE_LENGTH : len);
}
#define MYTRACE_END() mytrace_end()
static inline void mytrace_end() {
    char c = 'E';
    if (mytrace_marker_fd == -1) {
        return;
    }
    write(mytrace_marker_fd, &c, 1);
}
#define MYTRACE_ASYNC_BEGIN(name, cookie) mytrace_async_begin(name, cookie)
static inline void mytrace_async_begin(const char* name, int32_t cookie) {
    char buf[MYTRACE_MESSAGE_LENGTH];
    size_t len = 0;
    if (mytrace_marker_fd == -1) {
        return;
    }
    len = snprintf(buf, MYTRACE_MESSAGE_LENGTH, "S|%d|%s|%d", getpid(), name, cookie);
    write(mytrace_marker_fd, buf, len > MYTRACE_MESSAGE_LENGTH ? MYTRACE_MESSAGE_LENGTH : len);
}

#define MYTRACE_ASYNC_END(name, cookie) mytrace_async_end(name, cookie)
static inline void mytrace_async_end(const char* name, int32_t cookie) {
    char buf[MYTRACE_MESSAGE_LENGTH];
    size_t len = 0;
    if (mytrace_marker_fd == -1) {
        return;
    }
    len = snprintf(buf, MYTRACE_MESSAGE_LENGTH, "F|%d|%s|%d", getpid(), name, cookie);
    write(mytrace_marker_fd, buf, len > MYTRACE_MESSAGE_LENGTH ? MYTRACE_MESSAGE_LENGTH : len);
}

#else

#define MYTRACE_INIT()
#define MYTRACE_BEGIN(name)
#define MYTRACE_END()
#define MYTRACE_ASYNC_BEGIN(name, cookie)
#define MYTRACE_ASYNC_END(name, cookie)

#endif  // ENABLE_TRACE

#ifdef __cplusplus
}
#endif

#ifdef ENABLE_TRACE
#define MY_AUTO_TRACE(name) MyAutoTrace _auto_trace_(name);
#define MY_ASYNC_AUTO_TRACE(id, name, cookie) \
    MyAsyncTrace _auto_async_trace((id), (name), (cookie));

class MyAutoTrace {
public:
    explicit MyAutoTrace(const char* name) { MYTRACE_BEGIN(name); }

    ~MyAutoTrace() { MYTRACE_END(); }
};

class MyAsyncTrace {
public:
    explicit MyAsyncTrace(int id, const char* name, int32_t cookie) {
        snprintf(header_, MAX_TRACE_HEAD, "ut:%d-%d-%s", cookie, id, name);
        mytrace_async_begin(header_, cookie);
        cookie_ = cookie;
    }
    ~MyAsyncTrace() { mytrace_async_end(header_, cookie_); }

private:
    char header_[MAX_TRACE_HEAD];
    int32_t cookie_;
};

#else
#define MY_AUTO_TRACE(name)
#define MY_ASYNC_AUTO_TRACE(id, name, cookie)
#endif  // ENABLE_TRACE
#endif  // CUBE_NET_UTILS_MYTRACE_H_
