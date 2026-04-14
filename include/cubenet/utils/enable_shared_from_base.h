// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_UTILS_ENABLE_SHARED_FROM_THIS_H_
#define CUBE_NET_UTILS_ENABLE_SHARED_FROM_THIS_H_


#include <memory>


namespace cubenet {

class enable_shared_from_base
  : public std::enable_shared_from_this<enable_shared_from_base> {
public:
    enable_shared_from_base() = default;
    virtual ~enable_shared_from_base() = default;

protected:
    template <class Derived>
    std::shared_ptr<Derived> shared_from_base() {
        return std::static_pointer_cast<Derived>(shared_from_this());
    }
};

} // namespace cubenet

#endif // CUBENET_INCLUDE_UTILS_ENABLE_SHARED_FROM_THIS_H_
