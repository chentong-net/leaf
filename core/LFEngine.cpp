//
// Created by 81153 on 2026/1/19.
//

#include "LFEngine.h"
#include "LFMainDispatcher.h"

#include <cmath>
#include <iterator>

LFEngine& LFEngine::getInstance() {
    static LFEngine instance;
    return instance;
}

void LFEngine::init(LFRenderer& renderer) {
    if (m_renderer && m_renderer != &renderer) {
        discardContext();
    }

    m_renderer = &renderer;

    // Initialize time base for gesture timing synchronization
    m_startTime = std::chrono::steady_clock::now();

    LFText::setMeasureContext(m_renderer);
}

void LFEngine::shutdown() {
    LFRenderer* renderer = m_renderer;
    LFEventDispatcher::getInstance().reset();
    LFGlobalAnimationManager::getInstance().cancelAll();
    m_rootNode.reset();

    std::vector<PendingTextureDeletion> garbageTextures;
    {
        std::lock_guard<std::mutex> lock(m_gcMutex);
        garbageTextures.swap(m_garbageTextures);
    }
    if (renderer) {
        for (const auto& pending : garbageTextures) {
            if (pending.renderer == renderer && pending.texture > 0) {
                renderer->releaseTexture(pending.texture);
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_taskMutex);
        m_frameTasks.clear();
    }

    m_textInputCursorCallback = nullptr;
    m_renderer = nullptr;
    LFText::setMeasureContext(nullptr);
}

void LFEngine::discardContext() {
    LFEventDispatcher::getInstance().reset();
    LFGlobalAnimationManager::getInstance().cancelAll();
    m_rootNode.reset();

    {
        std::lock_guard<std::mutex> lock(m_gcMutex);
        m_garbageTextures.clear();
    }
    {
        std::lock_guard<std::mutex> lock(m_taskMutex);
        m_frameTasks.clear();
    }

    m_textInputCursorCallback = nullptr;
    m_renderer = nullptr;
    LFText::setMeasureContext(nullptr);
}

void LFEngine::setWindowSize(float width, float height, float scale) {
    if (m_windowWidth == width && m_windowHeight == height && m_pixelRatio == scale) return;
    m_windowWidth = width;
    m_windowHeight = height;
    m_pixelRatio = scale;

    // 窗口变了，根节点必须重新布局
    if (m_rootNode) {
        m_rootNode->markDirty();
    }
}

void LFEngine::setRoot(LFNode::Ptr root) {
    m_rootNode = root;
    if (m_rootNode) {
        m_rootNode->markDirty();
    }
}

void LFEngine::update(float dt) {
    // 1. Update gesture recognizers (for LongPress timing)
    if (m_rootNode) {
        double currentTime = getElapsedTime();

        auto& dispatcher = LFEventDispatcher::getInstance();
        dispatcher.update(currentTime, m_rootNode);

        auto focusedNode = dispatcher.getFocusedNode();
        const bool cursorVisible = std::fmod(currentTime, 1.0) < 0.5;
        auto previousBlinkNode = m_cursorBlinkNode.lock();
        if (focusedNode != previousBlinkNode ||
            cursorVisible != m_cursorBlinkVisible) {
            m_cursorBlinkNode = focusedNode;
            m_cursorBlinkVisible = cursorVisible;
            if (focusedNode) {
                focusedNode->markDirty();
            }
        }
    }

    // 2. 处理动画系统 (TODO: LFAnimator::update(dt))
    LFGlobalAnimationManager::getInstance().update(dt);

    // 3. 处理主线程任务。该队列独立于 Surface 生命周期，
    // 可在引擎重建后继续执行。
    LFMainDispatcher::drain();

    // 4. 处理帧任务。先交换出本帧快照，任务回调中可安全注册新任务。
    std::vector<LFFrameTask> frameTasks;
    {
        std::lock_guard<std::mutex> lock(m_taskMutex);
        frameTasks.swap(m_frameTasks);
    }

    std::vector<LFFrameTask> pendingTasks;
    pendingTasks.reserve(frameTasks.size());
    for (auto& task : frameTasks) {
        if (!task) {
            continue;
        }

        bool keepAlive = false;
        try {
            keepAlive = task();
        } catch (...) {
            LF_LOGI("Frame task threw an exception and was removed");
        }

        if (keepAlive && task) {
            pendingTasks.push_back(std::move(task));
        }
    }

    if (!pendingTasks.empty()) {
        std::lock_guard<std::mutex> lock(m_taskMutex);
        m_frameTasks.insert(
                m_frameTasks.begin(),
                std::make_move_iterator(pendingTasks.begin()),
                std::make_move_iterator(pendingTasks.end())
        );
    }

    // 5. 处理定时器 (TODO: LFTimer::update(dt))
    // 6. 执行 JS 里的 requestAnimationFrame
}


void LFEngine::render() {
    if (!m_renderer || !m_rootNode) return;

    if (!m_rootNode->isDirty() &&
        m_renderer->supportsDeferredPresentation()) {
        m_renderer->presentLastFrame();
        return;
    }

    // 先建立本帧渲染上下文，确保文本测量和绘制使用相同的DPR
    m_renderer->beginFrame(m_windowWidth, m_windowHeight, m_pixelRatio);

    // 布局
    // 布局后端内部会缓存结果，未发生布局变化时重复计算的开销较低。
    // 所以每帧调用是安全的，确保布局始终正确
    m_rootNode->calculateLayout(m_windowWidth, m_windowHeight);
    m_rootNode->clearDirtyTree();

    m_rootNode->render(*m_renderer);

    m_renderer->endFrame();

    // 资源回收
    // 处理上一帧或本帧逻辑中死掉的组件遗留的纹理
    std::vector<PendingTextureDeletion> garbageTextures;
    {
        std::lock_guard<std::mutex> lock(m_gcMutex);
        garbageTextures.swap(m_garbageTextures);
    }

    for (const auto& pending : garbageTextures) {
        if (pending.renderer == m_renderer && pending.texture > 0) {
            m_renderer->releaseTexture(pending.texture);
            LF_LOGI("GC Texture: %llu",
                    static_cast<unsigned long long>(pending.texture));
        }
    }

}

void LFEngine::recycleTexture(LFRenderer* renderer, LFTextureHandle texture) {
    if (!renderer || texture == 0) return;

    // 这是一个可能从任何线程调用的方法（取决于组件在哪析构）
    // 所以需要加锁保护
    std::lock_guard<std::mutex> lock(m_gcMutex);
    m_garbageTextures.push_back({renderer, texture});
}

double LFEngine::getElapsedTime() const {
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        now - m_startTime
    ).count() / 1000.0;  // Convert to seconds
}

void LFEngine::addFrameTask(LFFrameTask task) {
    if (!task) return;
    std::lock_guard<std::mutex> lock(m_taskMutex);
    m_frameTasks.push_back(task);
}

void LFEngine::setTextInputCursorCallback(LFTextInputCursorCallback callback) {
    m_textInputCursorCallback = callback;
}

bool LFEngine::hasPendingFrame() const {
    if (m_rootNode && m_rootNode->isDirty()) {
        return true;
    }
    if (LFGlobalAnimationManager::getInstance().hasActiveAnimations()) {
        return true;
    }
    if (LFMainDispatcher::hasPending()) {
        return true;
    }
    // 光标闪烁通过脏标记触发重绘，帧任务由平台空闲轮询驱动。
    return false;
}

void LFEngine::updateTextInputCursor(float x, float y, float lineHeight) {
    if (m_textInputCursorCallback) {
        m_textInputCursorCallback(x, y, lineHeight);
    }
}
