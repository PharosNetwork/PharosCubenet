// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0
#ifndef BTN_NETGAP_AGENT_SRC_LIBRARIES_SOAP_BTN_SOAP_HANDLER_H_
#define BTN_NETGAP_AGENT_SRC_LIBRARIES_SOAP_BTN_SOAP_HANDLER_H_

#include <condition_variable>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "src/libraries/http_proxy/btn_http_utils.h"
#include "src/libraries/soap/btn_soap_interface.h"
#include "src/libraries/thread/thread_pool.h"

namespace btn_netgap_agent {

const uint32_t HTTP_HANDLER_THREAD_NUM = 8;

class SoapHandler : public std::enable_shared_from_this<SoapHandler> {
public:
    explicit SoapHandler(const std::shared_ptr<SoapMethodInterface>& soap_method_interface);
    virtual ~SoapHandler();

public:
    virtual bool HandleSoapRequest(SvrResponsePtr res, SvrRequestPtr req);
    virtual bool HandleSoapRequest(SvrsResponsePtr res, SvrsRequestPtr req);

protected:
    virtual bool HandleSoapRequestPool(SvrResponsePtr res, SvrRequestPtr req);
    virtual bool HandleSoapRequestPool(SvrsResponsePtr res, SvrsRequestPtr req);

    bool HandleGetWsdl(SvrResponsePtr res, SvrRequestPtr req) const;
    bool HandleGetWsdl(SvrsResponsePtr res, SvrsRequestPtr req) const;

private:
    std::shared_ptr<SoapMethodInterface> soap_method_interface_;
    ThreadPoolPtr th_pool_{nullptr};
};
using SoapHandlerPtr = std::shared_ptr<SoapHandler>;

}  // namespace btn_netgap_agent

#endif  // BTN_NETGAP_AGENT_SRC_LIBRARIES_SOAP_BTN_SOAP_HANDLER_H_
