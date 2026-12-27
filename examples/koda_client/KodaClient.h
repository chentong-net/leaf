#ifndef KODA_CLIENT_APP_H
#define KODA_CLIENT_APP_H

#include "LFEngine.h"

#include <functional>
#include <memory>

namespace koda_client {

using ReadyCallback = std::function<void(LFNode::Ptr)>;

bool isAvailable();
LFNode::Ptr start(ReadyCallback onReady = {});
void initializeFromCommandLine(int argc, char** argv);

class KodaClientApp {
public:
    using Ptr = std::shared_ptr<KodaClientApp>;

    static Ptr create(bool mobile = false);
    LFNode::Ptr start();

private:
    explicit KodaClientApp(bool mobile);

    bool m_mobile = false;
};

} // namespace koda_client

#endif // KODA_CLIENT_APP_H
