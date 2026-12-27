#ifndef KODA_CLIENT_DESKTOP_H
#define KODA_CLIENT_DESKTOP_H

#include "LFEngine.h"

#include <memory>

namespace koda_client {

class KodaClientDesktop final {
public:
    using Ptr = std::shared_ptr<KodaClientDesktop>;

    static Ptr create();
    LFNode::Ptr start();

private:
    KodaClientDesktop() = default;
};

} // namespace koda_client

#endif // KODA_CLIENT_DESKTOP_H
