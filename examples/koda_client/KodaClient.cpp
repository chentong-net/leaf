#include "KodaClient.h"

#include "KodaServerBackground.h"

#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
#include "KodaClientMobile.h"
#elif defined(LEAF_PLATFORM_MACOS) || defined(LEAF_PLATFORM_WINDOWS)
#include "KodaClientDesktop.h"
#endif

#include <string>
#include <string_view>
#include <utility>

namespace {

bool hasArgument(int argc, char** argv, const char* expected) {
    for (int index = 1; index < argc; ++index) {
        if (argv[index] && std::string_view(argv[index]) == expected) {
            return true;
        }
    }
    return false;
}

} // namespace

namespace koda_client {

bool isAvailable() {
#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS) || \
        defined(LEAF_PLATFORM_MACOS) || \
        defined(LEAF_PLATFORM_WINDOWS)
    return true;
#else
    return false;
#endif
}

LFNode::Ptr start(ReadyCallback onReady) {
#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
    auto client = KodaClientMobile::create();
    return client->start(
            [client, onReady = std::move(onReady)](LFNode::Ptr root) {
                if (onReady) onReady(std::move(root));
            });
#elif defined(LEAF_PLATFORM_MACOS) || defined(LEAF_PLATFORM_WINDOWS)
    (void)onReady;
    auto client = KodaClientDesktop::create();
    return client->start();
#else
    (void)onReady;
    return std::make_shared<LFNode>();
#endif
}

void initializeFromCommandLine(int argc, char** argv) {
    if (!hasArgument(argc, argv, "--server")) return;
    std::string error;
    (void)startServerInBackground(error);
}

} // namespace koda_client
