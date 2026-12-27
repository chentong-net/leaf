#ifndef KODA_CLIENT_MOBILE_H
#define KODA_CLIENT_MOBILE_H

#include "LFEngine.h"

#include <functional>
#include <memory>

namespace koda_client {

class KodaClientMobile final
        : public std::enable_shared_from_this<KodaClientMobile> {
public:
    using Ptr = std::shared_ptr<KodaClientMobile>;
    using ReadyCallback = std::function<void(LFNode::Ptr)>;

    static Ptr create();
    LFNode::Ptr start();
    LFNode::Ptr start(ReadyCallback onReady);

private:
    static LFNode::Ptr createStatusPage(
            const std::string& title,
            const std::string& detail,
            uint32_t detailColor);
    void showFailure(
            const std::string& title,
            const std::string& detail);
    bool notifyReady(LFNode::Ptr root);

    LFNode::Ptr m_root;
    ReadyCallback m_onReady;
};

} // namespace koda_client

#endif // KODA_CLIENT_MOBILE_H
