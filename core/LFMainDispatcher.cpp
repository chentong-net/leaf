#include "LFMainDispatcher.h"

#include "LFDef.h"

#include <deque>
#include <mutex>
#include <utility>

namespace {

std::deque<std::function<void()>>& pendingTasks() {
    static std::deque<std::function<void()>> tasks;
    return tasks;
}

std::mutex& pendingTasksMutex() {
    static std::mutex mutex;
    return mutex;
}

} // namespace

void LFMainDispatcher::post(std::function<void()> task) {
    if (!task) {
        return;
    }

    std::lock_guard<std::mutex> lock(pendingTasksMutex());
    pendingTasks().push_back(std::move(task));
}

void LFMainDispatcher::drain() {
    std::deque<std::function<void()>> tasks;
    {
        std::lock_guard<std::mutex> lock(pendingTasksMutex());
        tasks.swap(pendingTasks());
    }

    for (auto& task : tasks) {
        if (!task) {
            continue;
        }
        try {
            task();
        } catch (...) {
            LF_LOGI("Main dispatcher task threw an exception and was removed");
        }
    }
}

bool LFMainDispatcher::hasPending() {
    std::lock_guard<std::mutex> lock(pendingTasksMutex());
    return !pendingTasks().empty();
}
