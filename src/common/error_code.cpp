// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#include <map>
#include "include/cubenet/common/error_code.h"

namespace cubenet {

std::string GetStringForErrorCode(ErrorCode error_code) {
//    static const std::map<ErrorCode, std::string> descs = {
//        { Ok, "success" },
//        { ParseConfigPathFailed, "parse config path failed" },
//        { ParseConfigFailed, "parse config failed" },
//        { InitClientFailed, "init btn client failed" },
//        { StartClientFailed, "start btn client failed" },
//        { RegisterFailed, "register to tn failed" },
//        { NodeNotInBtn, "node not in the btn" },
//        { NoChannelUseable, "no channel useable now" },
//        { ChannelSendFailed, "channel send message failed" },
//        { UpdateNotComplete, "update regisiter info not finish" },
//        { UpdateRegisterInfoFailed, "update register info failed" }
//    };
//
//    auto it = descs.find(error_code);
//    if (it != descs.end()) {
//        return it->second;
//    } else {
        return "error unknown or no desc";
//    }
}


} // end namespace cubenet
