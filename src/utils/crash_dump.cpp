// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include "include/cubenet/utils/crash_dump.h"

#include <dlfcn.h>
#include <errno.h>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <unwind.h>

#include <exception>
#include <string>

#include "include/cubenet/log/logging.h"
#include "include/cubenet/utils/utils.h"

namespace cubenet {
namespace {
int kSignals[] = {SIGABRT, SIGFPE, SIGILL, SIGSEGV, SIGBUS, SIGTRAP};
struct sigaction sOldSigActions[sizeof(kSignals) / sizeof(int)];
const int kBufLen = 512;   // NOLINT
uint32_t s_crash_count = 0;   // NOLINT
const int kWaitTime = 1000 * 1000;   // NOLINT
const int kWaitCount = 10;   // NOLINT

}  // namespace

class CrashDump {
public:
    CrashDump() = default;
    ~CrashDump() = default;

public:
    static bool Init() {
        const int max_dump_size = 1;
        void* dump[max_dump_size];
        backtrace(dump, 0);  // avoid deadlock when segv in malloc

        void* handle = dlopen("libgcc_s.so.1", RTLD_NOW);
        if (handle == NULL) {
            CUBE_LOG_ERROR("open libgcc_s.so.1 error %s", dlerror());
            return false;
        }
        backtrace_func_ = (_Unwind_Reason_Code(*)(_Unwind_Trace_Fn, void*))dlsym(handle, "_Unwind_Backtrace");
        getip_func_ = (_Unwind_Ptr(*)(struct _Unwind_Context*))dlsym(handle, "_Unwind_GetIP");
        getgr_func_ = (_Unwind_Word(*)(struct _Unwind_Context*, int))dlsym(handle, "_Unwind_GetGR");
        getcfa_func_ = (_Unwind_Word(*)(struct _Unwind_Context*))dlsym(handle, "_Unwind_GetCFA");
        return true;
    }

    static bool Dump(int sig_num, siginfo_t* sig, void* ctx) {
        char buf[kBufLen];
        pid_t pid = getpid();
        snprintf(buf, kBufLen, "crash_log_%d", pid);
        int fd = open(buf, O_WRONLY | O_CREAT | O_APPEND | S_IRUSR, 0666);
        if (fd == -1) {
            snprintf(buf, kBufLen, "/tmp/crash_log_%d", pid);
            fd = open(buf, O_WRONLY | O_CREAT | O_APPEND | S_IRUSR, 0666);
        }

        if (fd == -1) {
            CUBE_LOG_WARN("fd is -1");
            return false;
        }

        OutputToFile(fd, buf);

        DumpSignal(fd, sig);
        DumpStack(fd, ctx);

        DumpMaps(fd);
        DumpStatus(fd);
        DumpLimits(fd);
        DumpSysMem(fd);
        close(fd);

        return true;
    }

private:
    struct StackTrace {
        void** array_;
        _Unwind_Word cfa_;
        int depth_;
        int size_;
    };

    static bool DumpSignal(int fd, siginfo_t* sig) {
        char buf[kBufLen];
        if (sig->si_code == SI_USER || sig->si_code == SI_QUEUE || sig->si_code == SI_TKILL) {
            snprintf(buf, kBufLen, "signo=%d, code=%d, pid=%d, uid=%d, addr=%p\n\n", sig->si_signo, sig->si_code,
                     sig->si_pid, sig->si_uid, sig->si_addr);

        } else {
            snprintf(buf, kBufLen, "signo=%d, code=%d, addr=%p\n\n", sig->si_signo, sig->si_code, sig->si_addr);
        }
        OutputToFile(fd, buf);
        return true;
    }

    static bool DumpMaps(int fd) {
        OutputToFile(fd, "------------------- maps start -------------------\n");
        Copy(fd, "/proc/self/maps");
        OutputToFile(fd, "-------------------  maps end  -------------------\n\n");
        return true;
    }

    static bool DumpSysMem(int fd) {
        OutputToFile(fd, "------------------- meminfo start -------------------\n");
        Copy(fd, "/proc/meminfo");
        OutputToFile(fd, "-------------------  meminfo end  -------------------\n\n");
        return true;
    }

    static bool DumpStack(int fd, void* ctx) {
        char buf[kBufLen];
        OutputToFile(fd, "------------------- stack start -------------------\n");

        snprintf(buf, kBufLen, "tid=%d, thread_name=", Gettid());
        if (-1 == write(fd, buf, strlen(buf))) {
            CUBE_LOG_WARN("write buf is -1");
            return false;
        }
        snprintf(buf, kBufLen, "/proc/self/task/%d/comm", Gettid());
        Copy(fd, buf);

        DumpRegs(fd, ctx);

        OutputToFile(fd, "stack:\n");

        const int max_dump_size = 50;
        void* dump[max_dump_size];
        int size = backtrace(dump, max_dump_size);

        // use backtrace_symbols_fd to avoid malloc
        backtrace_symbols_fd(dump, size, fd);

        OutputToFile(fd, "-------------------  stack end  -------------------\n\n");

        return true;
    }

    static bool DumpRegs(int fd, void* ctx) {
        if (ctx == nullptr) {
            CUBE_LOG_WARN("ctx is null");
            return false;
        }

        ucontext_t* uc = reinterpret_cast<ucontext_t*>(ctx);

        char buf[kBufLen];
        OutputToFile(fd, "regs:\n");

        snprintf(buf, kBufLen, "RAX=%p, RBX=%p, RCX=%p, RDX=%p\n",
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RAX]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RBX]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RCX]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RDX]));  // NOLINT
        OutputToFile(fd, buf);

        snprintf(buf, kBufLen, "RSP=%p, RBP=%p, RSI=%p, RDI=%p\n",
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RSP]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RBP]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RSI]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RDI]));  // NOLINT
        OutputToFile(fd, buf);

        snprintf(buf, kBufLen, "R8=%p, R9=%p, R10=%p, R11=%p\n",
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R8]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R9]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R10]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R11]));  // NOLINT
        OutputToFile(fd, buf);

        snprintf(buf, kBufLen, "R12=%p, R13=%p, R14=%p, R15=%p\n",
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R12]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R13]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R14]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_R15]));  // NOLINT
        OutputToFile(fd, buf);

        snprintf(buf, kBufLen, "RIP=%p, EFLAGS=%p, CSGSFS=%p, ERR=%p\n\n",
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_RIP]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_EFL]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_CSGSFS]),  // NOLINT
                 reinterpret_cast<void*>(uc->uc_mcontext.gregs[REG_ERR]));  // NOLINT
        OutputToFile(fd, buf);

        return true;
    }

    static bool DumpLimits(int fd) {
        OutputToFile(fd, "------------------- limits start -------------------\n");
        Copy(fd, "/proc/self/limits");
        OutputToFile(fd, "-------------------  limits end  -------------------\n\n");
        return true;
    }

    static bool DumpStatus(int fd) {
        OutputToFile(fd, "------------------- status start -------------------\n");
        Copy(fd, "/proc/self/status");
        OutputToFile(fd, "------------------- status end -------------------\n\n");
        return true;
    }

    static _Unwind_Reason_Code DumpFrameCallback(struct _Unwind_Context* ctx, void* a) {
        StackTrace* arg = reinterpret_cast<StackTrace*>(a);   // NOLINT

        if (arg->depth_ != -1) {
            arg->array_[arg->depth_] = reinterpret_cast<void*>(getip_func_(ctx));   // NOLINT
            _Unwind_Word cfa = getcfa_func_(ctx);
            printf("stack %p\n", arg->array_[arg->depth_]);
            if (arg->depth_ > 0 && arg->array_[arg->depth_ - 1] == arg->array_[arg->depth_] && cfa == arg->cfa_) {
                return _URC_END_OF_STACK;
            }
            arg->cfa_ = cfa;
        }
        if (++arg->depth_ == arg->size_) {
            return _URC_END_OF_STACK;
        }
        return _URC_NO_REASON;
    }

    static bool DumpFrame(int fd) {
        void* array[50];
        StackTrace arg = {array, 0, -1, 50};

        backtrace_func_(DumpFrameCallback, &arg);

        if (arg.depth_ > 1 && arg.array_[arg.depth_ - 1] == NULL)
            --arg.depth_;
        // return arg.depth != -1 ? arg.depth : 0;
        return true;
    }

    static bool Copy(int dest_fd, const char* src) {
        int src_fd = open(src, O_RDONLY);
        if (src_fd == -1) {
            CUBE_LOG_WARN("src_fd is -1");
            return false;
        }
        char buf[kBufLen];
        int len = 0;
        while ((len = read(src_fd, buf, kBufLen)) > 0) {
            if (-1 == write(dest_fd, buf, len)) {
                CUBE_LOG_WARN("write buf is -1");
                return false;
            }
        }
        return true;
    }

    static bool OutputToFile(int fd, const char* s) {
        if (-1 == write(fd, s, strlen(s))) {
            CUBE_LOG_WARN("write buf is -1");
            return false;
        }
        return true;
    }

    static _Unwind_Reason_Code (*backtrace_func_)(_Unwind_Trace_Fn, void*);
    static _Unwind_Ptr (*getip_func_)(struct _Unwind_Context*);
    static _Unwind_Word (*getgr_func_)(struct _Unwind_Context*, int);
    static _Unwind_Word (*getcfa_func_)(struct _Unwind_Context*);
};

_Unwind_Reason_Code (*CrashDump::backtrace_func_)(_Unwind_Trace_Fn, void*) = nullptr;
_Unwind_Ptr (*CrashDump::getip_func_)(struct _Unwind_Context*) = nullptr;
_Unwind_Word (*CrashDump::getgr_func_)(struct _Unwind_Context*, int) = nullptr;
_Unwind_Word (*CrashDump::getcfa_func_)(struct _Unwind_Context*) = nullptr;

/*
enum Register {
    X86_64_RAX,
    X86_64_RDX,
    X86_64_RCX,
    X86_64_RBX,
    X86_64_RSI,
    X86_64_RDI,
    X86_64_RBP,
    X86_64_RSP,
    X86_64_R8,
    X86_64_R9,
    X86_64_R10,
    X86_64_R11,
    X86_64_R12,
    X86_64_R13,
    X86_64_R14,
    X86_64_R15,
    X86_64_RIP
};
*/

bool InitCrashDump() {
    return CrashDump::Init();
}

bool DumpCrash(int sig_num, siginfo_t* sig, void* ctx) {
    return CrashDump::Dump(sig_num, sig, ctx);
}

void CrashHandler(int sig_num, siginfo_t* sig_info, void* ctx) {
    uint32_t crash_count = __sync_fetch_and_add(&s_crash_count, 1);

    // restore signal handler on every signal handle thread
    for (size_t i = 0; i < sizeof(kSignals) / sizeof(int); ++i) {
        if (sigaction(kSignals[i], &sOldSigActions[i], nullptr)) {
            CUBE_LOG_ERROR("sigaction error %d", errno);
        }
    }

    if (crash_count > 0) {
        int wait_count = kWaitCount - crash_count;
        while (wait_count-- > 0) {
            // wait to avoid more signals
            usleep(kWaitTime);
        }

#ifdef ENABLE_TEE
        // waiting for bufferlog thread printing all unprinted logs in shared buffer
        sleep(1);
#endif
        // exit immediately
        _exit(sig_num);
        return;
    }

    // only the first signal can come here
    CrashDump::Dump(sig_num, sig_info, ctx);

#ifdef ENABLE_TEE
    // waiting for bufferlog thread printing all unprinted logs in shared buffer
    sleep(1);
#endif

    //  CubeNetLogging::get_mutable_instance().DestroyLogging();

    // kill self to exit
    pthread_kill(pthread_self(), sig_num);
}

void SetUpCrashHandler() {
    InitCrashDump();
    struct sigaction action;
    sigemptyset(&action.sa_mask);
    action.sa_sigaction = &CrashHandler;
    action.sa_flags = SA_SIGINFO;

    // set signal handler for signal SIGABRT, SIGFPE, SIGILL, SIGSEGV, SIGBUS
    for (size_t i = 0; i < sizeof(kSignals) / sizeof(int); ++i) {
        struct sigaction old_action;
        memset(&old_action, 0, sizeof(old_action));

        if (sigaction(kSignals[i], &action, &old_action) < 0) {
            CUBE_LOG_ERROR("sigaction error %d, %s", kSignals[i], strerror(errno));
        } else {
            sOldSigActions[i] = old_action;
        }
    }
}

void UncaughtExceptionHandler() {
    std::exception_ptr eptr = std::current_exception();
    std::string err;
    std::string name;

    try {
        if (eptr) {
            std::rethrow_exception(eptr);
        }
    } catch (const std::exception& e) {
        err = e.what();
        name = typeid(e).name();
    }

    try {
        CUBE_LOG_ERROR("uncaught exception %s, %s", name.c_str(), err.c_str());
    } catch (...) {
    }

    abort();
}

void SetUpUncaughtExceptionHandler() {
    std::set_terminate(UncaughtExceptionHandler);
}
}  // namespace cubenet
