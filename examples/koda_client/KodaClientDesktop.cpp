#include "KodaClientDesktop.h"

#include "KodaClientRuntime.h"

namespace koda_client {

KodaClientDesktop::Ptr KodaClientDesktop::create() {
    return std::shared_ptr<KodaClientDesktop>(new KodaClientDesktop());
}

LFNode::Ptr KodaClientDesktop::start() {
    auto store = detail::createConnectedStore();
    return detail::createClientRoot(
            std::move(store),
            detail::KodaClientViewport::Desktop);
}

} // namespace koda_client
