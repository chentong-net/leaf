#include "LFJniLifecycle.h"

#if defined(LEAF_PLATFORM_ANDROID)

#include <mutex>
#include <vector>

namespace {

struct Handlers {
    LFJniLifecycle::Handler onLoad = nullptr;
    LFJniLifecycle::Handler onUnload = nullptr;
};

std::mutex& handlersMutex() {
    static std::mutex mutex;
    return mutex;
}

std::vector<Handlers>& handlers() {
    static std::vector<Handlers> registrations;
    return registrations;
}

std::vector<Handlers> snapshotHandlers() {
    std::lock_guard<std::mutex> lock(handlersMutex());
    return handlers();
}

} // namespace

namespace LFJniLifecycle {

void registerHandlers(Handler onLoad, Handler onUnload) {
    if (!onLoad && !onUnload) return;
    std::lock_guard<std::mutex> lock(handlersMutex());
    handlers().push_back({onLoad, onUnload});
}

void notifyLoad(JNIEnv* env) {
    for (const Handlers& registration : snapshotHandlers()) {
        if (registration.onLoad) registration.onLoad(env);
    }
}

void notifyUnload(JNIEnv* env) {
    for (const Handlers& registration : snapshotHandlers()) {
        if (registration.onUnload) registration.onUnload(env);
    }
}

} // namespace LFJniLifecycle

#endif
