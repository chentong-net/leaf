#ifndef LEAF_LFMAINDISPATCHER_H
#define LEAF_LFMAINDISPATCHER_H

#include <functional>

/**
 * 在引擎主循环线程执行任务的进程级调度器。
 *
 * 队列独立于渲染引擎和图形 Surface 的生命周期，只在进程退出时释放。
 */
class LFMainDispatcher {
public:
    static void post(std::function<void()> task);
    static void drain();
    static bool hasPending();

private:
    LFMainDispatcher() = delete;
};

#endif // LEAF_LFMAINDISPATCHER_H
