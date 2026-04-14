// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_UTILS_MACRO_HELPER_H_
#define CUBE_NET_UTILS_MACRO_HELPER_H_

namespace cubenet {

template <typename F>
struct privDefer {
    F f_;

    explicit privDefer(F f) : f_(f) {}

    ~privDefer() {
        f_();
    }
};

template <typename F>
privDefer<F> defer_func(F f) {
    return privDefer<F>(f);
}

}  // namespace cubenet

#define POINTER(TYPE)                              \
    using TYPE##RawPtr = TYPE*;                    \
    using TYPE##SharedPtr = std::shared_ptr<TYPE>; \
    using TYPE##SPtr = std::shared_ptr<TYPE>;      \
    using TYPE##WPtr = std::weak_ptr<TYPE>;        \
    using TYPE##Ptr = std::unique_ptr<TYPE>;       \
    using TYPE##UPtr = std::unique_ptr<TYPE>;

#define DEFER_1(x, y) x##y
#define DEFER_2(x, y) DEFER_1(x, y)
#define DEFER_3(x)    DEFER_2(x, __COUNTER__)
#define DEFER(code)                                     \
    auto DEFER_3(_defer_) = cubenet::defer_func([&]() { \
        code;                                           \
    })
#define RPCCLOSURE(cb) reinterpret_cast<RPCClosure*>(cb)
#define DISALLOW_COPY_AND_ASSIGN(CLASS)      \
    CLASS(const CLASS&) = delete;            \
    CLASS& operator=(const CLASS&) = delete; \
    CLASS(CLASS&&) = delete;                 \
    CLASS& operator=(CLASS&&) = delete;

#define SAFE_DELETE(P)  \
    if (P != nullptr) { \
        delete P;       \
        P = nullptr;    \
    }

#define SAFE_FREE(P)    \
    if (P != nullptr) { \
        free(P);        \
        P = nullptr;    \
    }

#define SAFE_DELETE_CONTAINER(P) \
    for (auto& e : P) {          \
        SAFE_DELETE(e);          \
    }

#define MACRO_LIKELY(x)   __builtin_expect(!!(x), 1)
#define MACRO_UNLIKELY(x) __builtin_expect(!!(x), 0)

#define ABORT()        \
    {                  \
        DESTROY_LOG(); \
        abort();       \
    }

#define CUBENET_ASSERT(x)            \
    do {                            \
        if (MACRO_UNLIKELY(!(x))) { \
            ABORT();                \
        }                           \
    } while (0)

#ifdef DEBUG
#define CUBENET_ASSERT_DEBUG(exp) CUBENET_ASSERT(exp)
#else
#define CUBENET_ASSERT_DEBUG(exp)
#endif

#define MEMORY_BARRIER \
    { asm volatile("mfence" ::: "memory"); }

#define ENUM_TYPE_MEMBER(a, b) a = b,

#define ENUM_TYPE_CASE_STRING(a, b) \
    case a:                         \
        return #a;

// clang-format off
#define ENUM_DEFINE_WITH_TO_STRING(type_name, under_type, entrys)   \
enum type_name : under_type {                                       \
        entrys(ENUM_TYPE_MEMBER)                                    \
};                                                                  \
                                                                    \
inline std::string type_name##ToString(type_name type) {            \
    switch (type) {                                                 \
        entrys(ENUM_TYPE_CASE_STRING)                               \
        default:                                                    \
            return "Unknown";                                       \
    }                                                               \
}
// clang-format on

// clang-format off
#define DECLARE_METHOD_SIGNATURE(ReturnType, MethodName, ConstQualifier, IsNoexcept, ...) \
    ReturnType MethodName(__VA_ARGS__) ConstQualifier noexcept(IsNoexcept)

#define DECLARE_CLASS_METHOD_SIGNATURE(ReturnType,     \
                                       ClassName,      \
                                       MethodName,     \
                                       ConstQualifier, \
                                       IsNoexcept,     \
                                       ...)            \
    DECLARE_METHOD_SIGNATURE(ReturnType,               \
                             ClassName::MethodName,    \
                             ConstQualifier,           \
                             IsNoexcept,               \
                             ##__VA_ARGS__)
// clang-format on

// #define GET_ARRAY_SIZE(type) std::tuple_size<type>::value

#endif  // CUBE_NET_UTILS_MACRO_HELPER_H_
