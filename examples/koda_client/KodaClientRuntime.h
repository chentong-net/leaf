#ifndef KODA_CLIENT_RUNTIME_H
#define KODA_CLIENT_RUNTIME_H

#include "KodaClientStore.h"
#include "LFEngine.h"

#include <memory>

namespace koda_client::detail {

enum class KodaClientViewport {
    Desktop,
    Mobile
};

std::shared_ptr<KodaClientStore> createConnectedStore();
LFNode::Ptr createClientRoot(
        std::shared_ptr<KodaClientStore> store,
        KodaClientViewport viewport);

} // namespace koda_client::detail

#endif // KODA_CLIENT_RUNTIME_H
