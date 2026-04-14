// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBELIBP2P_OUTCOME_REGISTER_HPP
#define CUBELIBP2P_OUTCOME_REGISTER_HPP

#include <system_error>  // bring in std::error_code et al
#include <string>
#include <boost/config.hpp>  // for BOOST_SYMBOL_EXPORT

#ifndef CUBELIBP2P_EXPORT
#if defined(BOOST_SYMBOL_EXPORT)
#define CUBELIBP2P_EXPORT BOOST_SYMBOL_EXPORT
#else
#define CUBELIBP2P_EXPORT
#endif
#endif

#define OUTCOME_USE_STD_IN_PLACE_TYPE 1

namespace __cubelibp2p {

template <typename T>
class Category : public std::error_category {
  public:
    const char* name() const noexcept final {
        return typeid(T).name();  // enum Errc -> 4Errc
    }

    std::string message(int c) const final {
        return toString(static_cast<T>(c));
    }

    static std::string toString(T t) {
        static_assert(!std::is_same<T, T>::value,
                      "toString<T>() was not specialised for the type T supplied");
        return "";
    }

    CUBELIBP2P_EXPORT static const Category<T>& get() {
        static const Category<T> c;
        return c;
    }

    ~Category() override = default;
    Category(const Category&) = delete;
    Category& operator=(const Category&) = delete;
    Category(Category&&) = delete;
    Category& operator=(Category&&) = delete;

  private:
    Category() = default;
}; /* end of class */

}  // namespace __cubelibp2p

#define __OUTCOME_DEFINE_MAKE_ERROR_CODE(Enum)                         \
    extern std::error_code make_error_code(Enum e) {                   \
        return {static_cast<int>(e), __cubelibp2p::Category<Enum>::get()}; \
    }

#define __OUTCOME_DECLARE_MAKE_ERROR_CODE(Enum) std::error_code make_error_code(Enum e);

/// MUST BE EXECUTED A FILE LEVEL (no namespace) in HPP
// ns - fully qualified enum namespace. Example: cubelibp2p::common
// Enum - enum name. Example: EncodeError
#define OUTCOME_HPP_DECLARE_ERROR_2(ns, Enum) \
    namespace ns {                            \
    __OUTCOME_DECLARE_MAKE_ERROR_CODE(Enum)   \
    }                                         \
                                              \
    template <>                               \
    struct std::is_error_code_enum<ns::Enum> : std::true_type {};

/// MUST BE EXECUTED A FILE LEVEL (global namespace) in HPP
// Enum - enum name. Example: EncodeError
#define OUTCOME_HPP_DECLARE_ERROR_1(Enum)   \
    __OUTCOME_DECLARE_MAKE_ERROR_CODE(Enum) \
    template <>                             \
    struct std::is_error_code_enum<Enum> : std::true_type {};

/// MUST BE EXECUTED AT FILE LEVEL(no namespace) IN CPP
// ns - fully qualified enum namespace. Example: cubelibp2p::common
// Enum - enum name. Example: EncodeError
// Name - variable name. Example: e
#define OUTCOME_CPP_DEFINE_CATEGORY_3(ns, Enum, Name) \
    namespace ns {                                    \
    __OUTCOME_DEFINE_MAKE_ERROR_CODE(Enum)            \
    };                                                \
    template <>                                       \
    std::string __cubelibp2p::Category<ns::Enum>::toString(ns::Enum Name)

/// MUST BE EXECUTED AT FILE LEVEL(global namespace) IN CPP
// Enum - enum name. Example: EncodeError
// Name - variable name. Example: e
#define OUTCOME_CPP_DEFINE_CATEGORY_2(Enum, Name) \
    __OUTCOME_DEFINE_MAKE_ERROR_CODE(Enum)        \
    template <>                                   \
    std::string __cubelibp2p::Category<Enum>::toString(Enum Name)

// kind of "macro overloading"
#define __GET_MACRO_3(_1, _2, _3, NAME, ...) NAME
#define __GET_MACRO_2(_1, _2, NAME, ...)     NAME

/// with 3 args: OUTCOME_CPP_DEFINE_CATEGORY_3
/// with 2 args: OUTCOME_CPP_DEFINE_CATEGORY_2
#define OUTCOME_CPP_DEFINE_CATEGORY(...)                                                     \
    __GET_MACRO_3(__VA_ARGS__, OUTCOME_CPP_DEFINE_CATEGORY_3, OUTCOME_CPP_DEFINE_CATEGORY_2) \
    (__VA_ARGS__)

/// with 2 args: OUTCOME_CPP_DEFINE_CATEGORY_2
/// with 1 arg : OUTCOME_CPP_DEFINE_CATEGORY_1
#define OUTCOME_HPP_DECLARE_ERROR(...)                                                   \
    __GET_MACRO_2(__VA_ARGS__, OUTCOME_HPP_DECLARE_ERROR_2, OUTCOME_HPP_DECLARE_ERROR_1) \
    (__VA_ARGS__)

#endif  // CUBELIBP2P_OUTCOME_REGISTER_HPP
