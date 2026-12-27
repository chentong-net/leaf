#ifndef KODA_CLIENT_MOBILE_APP_H
#define KODA_CLIENT_MOBILE_APP_H

#include "LFEngine.h"

#include <functional>
#include <memory>

namespace koda_client {

class KodaClientApp;

class MobileKodaClientApp
        : public std::enable_shared_from_this<MobileKodaClientApp> {
public:
    using Ptr = std::shared_ptr<MobileKodaClientApp>;

    static Ptr create();
    LFNode::Ptr start();
    LFNode::Ptr start(std::function<void(LFNode::Ptr)> onReady);

private:
    static LFNode::Ptr createStatusPage(
            const std::string& title,
            const std::string& detail,
            uint32_t detailColor);
    void showFailure(
            const std::string& title,
            const std::string& detail);
    bool notifyReady(LFNode::Ptr root);

    std::shared_ptr<KodaClientApp> m_app;
    LFNode::Ptr m_root;
    std::function<void(LFNode::Ptr)> m_onReady;
};

} // namespace koda_client

#endif // KODA_CLIENT_MOBILE_APP_H
