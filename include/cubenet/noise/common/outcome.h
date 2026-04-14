// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0


#ifndef CUBELIBP2P_OUTCOME_HPP
#define CUBELIBP2P_OUTCOME_HPP

#include <outcome.hpp>

#include "include/cubenet/noise/common/outcome-register.h"

/**
 * __cpp_sized_deallocation macro interferes with protobuf generated files
 * and makes them uncompilable by means of clang
 * since it is not necessary outside of outcome internals
 * it can be safely undefined
 */
#ifdef __cpp_sized_deallocation
#undef __cpp_sized_deallocation
#endif

namespace outcome = OUTCOME_V2_NAMESPACE;

#endif  // CUBELIBP2P_OUTCOME_HPP
