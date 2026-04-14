// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "include/cubenet/common/type_define.h"

namespace cubenet {

class SessionCrypto {
  public:
    SessionCrypto() {}

    virtual ~SessionCrypto() {}

    virtual std::shared_ptr<bytes> Encrypt(std::shared_ptr<bytes> buffer) = 0;
    virtual std::shared_ptr<bytes> Decrypt(std::shared_ptr<bytes> buffer) = 0;
};

}  // namespace cubenet
