#ifndef KODA_CLIENT_H
#define KODA_CLIENT_H

#include "LFEngine.h"

#include <functional>

namespace koda_client {

using ReadyCallback = std::function<void(LFNode::Ptr)>;

bool isAvailable();
LFNode::Ptr start(ReadyCallback onReady = {});
void initializeFromCommandLine(int argc, char** argv);

} // namespace koda_client

#endif // KODA_CLIENT_H
