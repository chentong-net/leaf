//
// Created by Chen Tong on 2026/1/21.
// Event System - Event Dispatcher Implementation
//

#include "LFEventDispatcher.h"
#include "LFGestureArena.h"
#include "../gesture/LFGestureRecognizer.h"
#include "../view/base/LFTextInputTarget.h"
#include <algorithm>

namespace {

constexpr float kTapMoveTolerance = 10.0f;

bool isSameOrDescendant(const std::shared_ptr<LFNode>& node, const std::shared_ptr<LFNode>& ancestor) {
    if (!node || !ancestor) return false;
    LFNode* current = node.get();
    while (current) {
        if (current == ancestor.get()) {
            return true;
        }
        current = current->getParent();
    }
    return false;
}

bool isTextInput(const std::shared_ptr<LFNode>& node) {
    return node && dynamic_cast<LFTextInputTarget*>(node.get()) != nullptr;
}

uint64_t nextTextInputFocusRevision(uint64_t revision) {
    ++revision;
    return revision == 0 ? 1 : revision;
}

bool exceedsTapMoveTolerance(const LFTouchPoint& touch) {
    const float dx = touch.x - touch.startX;
    const float dy = touch.y - touch.startY;
    return dx * dx + dy * dy >
            kTapMoveTolerance * kTapMoveTolerance;
}

}

LFEventDispatcher& LFEventDispatcher::getInstance() {
    static LFEventDispatcher instance;
    return instance;
}

void LFEventDispatcher::dispatchTouchEvent(
    LFTouchEventType type,
    const std::vector<LFTouchPoint>& touches,
    const std::vector<LFTouchID>& changedIDs,
    std::shared_ptr<LFNode> root
) {
    if (!root || touches.empty()) return;

    // 1. Build event object
    LFTouchEvent event;
    event.type = type;
    event.touches = touches;
    event.changedTouches = changedIDs;
    event.timestamp = touches.empty() ? 0.0 : touches[0].timestamp;

    const bool isHoverMove = type == LFTouchEventType::Move &&
                             m_touchTargets.empty();
    if (isHoverMove) {
        LFHitTestResult hitResult = LFHitTestEngine::hitTest(
            root, touches[0].x, touches[0].y
        );
        updateHoverTarget(hitResult.getTarget());
        return;
    }

    // 2. Populate per-point lifecycle data from the previous active state.
    for (auto& point : event.touches) {
        auto activeIt = m_activeTouches.find(point.id);
        const bool isNewDown = type == LFTouchEventType::Down &&
            std::find(changedIDs.begin(), changedIDs.end(), point.id) != changedIDs.end();
        if (isNewDown || activeIt == m_activeTouches.end()) {
            point.startX = point.x;
            point.startY = point.y;
            point.lastX = point.x;
            point.lastY = point.y;
        } else {
            point.startX = activeIt->second.startX;
            point.startY = activeIt->second.startY;
            point.lastX = activeIt->second.lastX;
            point.lastY = activeIt->second.lastY;
        }
    }

    // 3. Update active touch point state
    for (auto id : changedIDs) {
        if (type == LFTouchEventType::Down &&
            (m_touchTargets.find(id) != m_touchTargets.end() ||
             m_touchCaptures.find(id) != m_touchCaptures.end())) {
            cancelOrphanedTouch(id, event);
        }
        if (type == LFTouchEventType::Down) {
            m_draggedTouches.erase(id);
        }
        auto it = std::find_if(event.touches.begin(), event.touches.end(),
            [id](const LFTouchPoint& t) { return t.id == id; });

        if (it != event.touches.end()) {
            if (type == LFTouchEventType::Down) {
                m_activeTouches[id] = *it;
            } else if (type == LFTouchEventType::Up || type == LFTouchEventType::Cancel) {
                m_activeTouches.erase(id);
            } else {
                if (exceedsTapMoveTolerance(*it)) {
                    m_draggedTouches.insert(id);
                }
                m_activeTouches[id] = *it;
            }
        }
    }

    // 4. Resolve a target for every changed pointer.
    std::vector<std::pair<LFTouchID, std::shared_ptr<LFNode>>> dispatchTargets;
    dispatchTargets.reserve(changedIDs.size());
    for (auto id : changedIDs) {
        auto pointIt = std::find_if(event.touches.begin(), event.touches.end(),
            [id](const LFTouchPoint& t) { return t.id == id; });
        if (pointIt == event.touches.end()) {
            continue;
        }

        std::shared_ptr<LFNode> target;
        if (type == LFTouchEventType::Down) {
            LFHitTestResult hitResult = LFHitTestEngine::hitTest(
                root, pointIt->x, pointIt->y
            );
            if (hitResult.hasTarget()) {
                target = hitResult.getTarget();
            } else {
                m_touchTargets.erase(id);
            }
        } else {
            auto targetIt = m_touchTargets.find(id);
            if (targetIt != m_touchTargets.end()) {
                target = targetIt->second.lock();
            }
        }
        dispatchTargets.emplace_back(id, std::move(target));
    }

    const auto focusedBefore =
            (type == LFTouchEventType::Down || type == LFTouchEventType::Up)
            ? getFocusedNode()
            : nullptr;
    bool preventFocusClear = false;
    bool targetInsideFocus = false;
    bool pointerDragged = !m_draggedTouches.empty();

    // 5. Dispatch each changed pointer using its own capture/target/bubble path.
    for (const auto& entry : dispatchTargets) {
        if (!entry.second) {
            cancelOrphanedTouch(entry.first, event);
            continue;
        }

        LFTouchEvent pointerEvent = event;
        pointerEvent.target = entry.second;
        pointerEvent.changedTouches = {entry.first};
        const auto pointIt = std::find_if(
            event.touches.begin(), event.touches.end(),
            [id = entry.first](const LFTouchPoint& point) {
                return point.id == id;
            });
        if (pointIt != event.touches.end()) {
            pointerEvent.timestamp = pointIt->timestamp;
        }

        if (!performDispatch(pointerEvent, root)) {
            cancelOrphanedTouch(entry.first, pointerEvent);
            continue;
        }
        preventFocusClear = preventFocusClear || pointerEvent.defaultPrevented;
        targetInsideFocus = targetInsideFocus ||
                isSameOrDescendant(entry.second, focusedBefore);
        pointerDragged = pointerDragged ||
                m_draggedTouches.find(entry.first) != m_draggedTouches.end() ||
                exceedsTapMoveTolerance(*pointIt);

        // Interception may retarget the Down event. Keep subsequent Move/Up/Cancel
        // events on the same effective target.
        if (type == LFTouchEventType::Down) {
            if (auto dispatchedTarget = pointerEvent.target.lock()) {
                m_touchTargets[entry.first] = dispatchedTarget;
            } else {
                m_touchTargets.erase(entry.first);
            }
        }
    }
    if (type == LFTouchEventType::Up &&
        focusedBefore &&
        !preventFocusClear &&
        !targetInsideFocus &&
        !pointerDragged &&
        getFocusedNode() == focusedBefore) {
        clearFocus();
    }

    // 6. Close arena and cleanup (Up/Cancel events)
    if (type == LFTouchEventType::Up || type == LFTouchEventType::Cancel) {
        auto& arenaManager = LFGestureArenaManager::getInstance();
        for (auto id : changedIDs) {
            // Close arena for this pointer (no more members can join)
            arenaManager.close(id);
            m_touchTargets.erase(id);
            m_touchCaptures.erase(id);
            m_draggedTouches.erase(id);
        }
    }
}

bool LFEventDispatcher::dispatchScrollEvent(
    float x,
    float y,
    float deltaX,
    float deltaY,
    uint32_t modifiers,
    std::shared_ptr<LFNode> root,
    LFScrollInputType inputType
) {
    if (!root || (deltaX == 0.0f && deltaY == 0.0f)) return false;

    LFHitTestResult hitResult = LFHitTestEngine::hitTest(root, x, y);
    if (!hitResult.hasTarget()) return false;

    LFScrollEvent event;
    event.x = x;
    event.y = y;
    event.deltaX = deltaX;
    event.deltaY = deltaY;
    event.modifiers = modifiers;
    event.inputType = inputType;
    event.target = hitResult.getTarget();

    performScrollDispatch(event, root);
    return event.defaultPrevented;
}

void LFEventDispatcher::dispatchKeyEvent(LFKeyEventType type, LFKeyCode keyCode, uint32_t modifiers, bool repeat) {
    auto focused = m_focusedNode.lock();
    if (!focused) return;

    LFKeyEvent event;
    event.type = type;
    event.keyCode = keyCode;
    event.modifiers = modifiers;
    event.repeat = repeat;
    event.target = focused;
    event.currentTarget = focused;

    invokeKeyListener(focused, event);
}

void LFEventDispatcher::dispatchCharInput(uint32_t codepoint) {
    auto focused = m_focusedNode.lock();
    if (!focused) return;

    LFKeyEvent event;
    event.type = LFKeyEventType::Char;
    event.codepoint = codepoint;
    event.keyCode = LFKeyCode::Unknown;
    event.target = focused;
    event.currentTarget = focused;

    invokeKeyListener(focused, event);
}

void LFEventDispatcher::setFocusedNode(const std::shared_ptr<LFNode>& node) {
    if (node && !node->isFocusable()) return;

    auto oldFocused = m_focusedNode.lock();
    const bool oldIsTextInput = isTextInput(oldFocused);
    const bool newIsTextInput = isTextInput(node);
    if (oldFocused == node) {
        if (newIsTextInput) {
            m_textInputFocusRevision.store(
                    nextTextInputFocusRevision(
                            m_textInputFocusRevision.load(
                                    std::memory_order_relaxed)),
                    std::memory_order_relaxed);
            node->markDirty();
        }
        return;
    }

    if (oldFocused) {
        oldFocused->setFocusState(false);
    }

    if (node) {
        m_focusedNode = node;
        node->setFocusState(true);
    } else {
        m_focusedNode.reset();
    }

    if (newIsTextInput) {
        m_textInputFocusRevision.store(
                nextTextInputFocusRevision(
                        m_textInputFocusRevision.load(
                                std::memory_order_relaxed)),
                std::memory_order_relaxed);
    } else if (oldIsTextInput) {
        m_textInputFocusRevision.store(0, std::memory_order_relaxed);
    }
}

void LFEventDispatcher::clearFocus(const std::shared_ptr<LFNode>& expectedNode) {
    auto focused = m_focusedNode.lock();
    if (!focused) return;
    if (expectedNode && expectedNode != focused) return;

    if (isTextInput(focused)) {
        m_textInputFocusRevision.store(0, std::memory_order_relaxed);
    }
    focused->setFocusState(false);
    m_focusedNode.reset();
}

std::shared_ptr<LFNode> LFEventDispatcher::getFocusedNode() const {
    return m_focusedNode.lock();
}

uint64_t LFEventDispatcher::getTextInputFocusRevision() const {
    return isTextInput(m_focusedNode.lock())
            ? m_textInputFocusRevision.load(std::memory_order_relaxed)
            : 0;
}

void LFEventDispatcher::reset() {
    clearFocus();
    m_textInputFocusRevision.store(0, std::memory_order_relaxed);
    updateHoverTarget(nullptr);
    m_touchTargets.clear();
    m_touchCaptures.clear();
    m_draggedTouches.clear();
    m_activeTouches.clear();
    LFGestureArenaManager::getInstance().clearAll();
}

void LFEventDispatcher::recordTouchParticipants(
        LFTouchID id,
        const std::shared_ptr<LFNode>& node,
        const LFTouchEvent& event) {
    if (!node) return;

    TouchCapture& capture = m_touchCaptures[id];
    if (capture.target.expired()) {
        capture.target = event.target;
    }

    const bool hasNode = std::any_of(
            capture.nodes.begin(), capture.nodes.end(),
            [&node](const std::weak_ptr<LFNode>& recorded) {
                auto existing = recorded.lock();
                return existing && existing.get() == node.get();
            });
    if (!hasNode) {
        capture.nodes.push_back(node);
    }

    for (const auto& recognizer : node->getGestureRecognizers()) {
        if (!recognizer) continue;
        const bool recorded = std::any_of(
                capture.recognizers.begin(), capture.recognizers.end(),
                [&recognizer](const std::weak_ptr<LFGestureRecognizer>& item) {
                    auto existing = item.lock();
                    return existing && existing.get() == recognizer.get();
                });
        if (!recorded) {
            capture.recognizers.push_back(recognizer);
        }
    }
}

void LFEventDispatcher::cancelOrphanedTouch(
        LFTouchID id,
        const LFTouchEvent& event) {
    auto captureIt = m_touchCaptures.find(id);
    if (captureIt != m_touchCaptures.end()) {
        TouchCapture capture = std::move(captureIt->second);
        m_touchCaptures.erase(captureIt);

        LFTouchEvent cancel = event;
        cancel.type = LFTouchEventType::Cancel;
        cancel.changedTouches = {id};
        cancel.defaultPrevented = false;
        cancel.propagationStopped = false;
        cancel.target = capture.target;
        cancel.touches.clear();
        for (const LFTouchPoint& touch : event.touches) {
            if (touch.id == id) {
                cancel.touches.push_back(touch);
                break;
            }
        }
        if (cancel.touches.empty()) {
            LFTouchPoint touch;
            touch.id = id;
            touch.timestamp = event.timestamp;
            cancel.touches.push_back(touch);
        }

        for (const auto& weakRecognizer : capture.recognizers) {
            if (auto recognizer = weakRecognizer.lock()) {
                recognizer->handleEvent(cancel);
            }
        }
        for (const auto& weakNode : capture.nodes) {
            auto node = weakNode.lock();
            if (!node) continue;
            cancel.currentTarget = node;
            auto listener = node->getOnTouchCancel();
            if (listener) listener(cancel);
        }
    }

    LFGestureArenaManager::getInstance().close(id);
    m_touchTargets.erase(id);
    m_draggedTouches.erase(id);
    m_activeTouches.erase(id);
}

bool LFEventDispatcher::performDispatch(
    LFTouchEvent& event,
    std::shared_ptr<LFNode> root
) {
    auto target = event.target.lock();
    if (!target) return false;

    // Build path from root to target
    std::vector<std::shared_ptr<LFNode>> path = buildEventPath(root, target);
    if (path.empty()) {
        return false;
    }

    // 1. Capture phase (from root to target, excluding target)
    capturePhase(event, path);

    // 2. Target phase
    if (!event.propagationStopped && target) {
        targetPhase(event, target);
    }

    // 3. Bubble phase (from target to root, excluding target)
    if (!event.propagationStopped) {
        bubblePhase(event, path);
    }
    return true;
}

void LFEventDispatcher::performScrollDispatch(
    LFScrollEvent& event,
    std::shared_ptr<LFNode> root
) {
    auto target = event.target.lock();
    if (!target) return;

    auto path = buildEventPath(root, target);
    if (path.empty()) {
        return;
    }
    captureScrollPhase(event, path);

    if (!event.propagationStopped && target) {
        targetScrollPhase(event, target);
    }

    if (!event.propagationStopped) {
        bubbleScrollPhase(event, path);
    }
}

void LFEventDispatcher::capturePhase(
    LFTouchEvent& event,
    const std::vector<std::shared_ptr<LFNode>>& path
) {
    event.phase = LFEventPhase::Capture;

    // From root to target (not including target)
    for (size_t i = 0; i < path.size() - 1; ++i) {
        if (event.propagationStopped) break;

        auto node = path[i];
        event.currentTarget = node;

        // Check if parent wants to intercept
        auto interceptListener = node->getOnInterceptTouchEvent();
        if (interceptListener) {
            if (interceptListener(event)) {
                // Parent intercepted, change target to parent
                event.target = node;

                // Truncate path to parent
                // We'll skip remaining capture and go straight to target phase on parent
                event.propagationStopped = true;
                targetPhase(event, node);
                return;
            }
        }

        // Invoke capture listener
        invokeListener(node, event);
    }
}

void LFEventDispatcher::captureScrollPhase(
    LFScrollEvent& event,
    const std::vector<std::shared_ptr<LFNode>>& path
) {
    event.phase = LFEventPhase::Capture;

    for (size_t i = 0; i + 1 < path.size(); ++i) {
        if (event.propagationStopped) break;

        auto node = path[i];
        event.currentTarget = node;
        invokeScrollListener(node, event);
    }
}

void LFEventDispatcher::targetPhase(
    LFTouchEvent& event,
    std::shared_ptr<LFNode> target
) {
    event.phase = LFEventPhase::Target;
    event.currentTarget = target;
    invokeListener(target, event);
}

void LFEventDispatcher::targetScrollPhase(
    LFScrollEvent& event,
    std::shared_ptr<LFNode> target
) {
    event.phase = LFEventPhase::Target;
    event.currentTarget = target;
    invokeScrollListener(target, event);
}

void LFEventDispatcher::bubblePhase(
    LFTouchEvent& event,
    const std::vector<std::shared_ptr<LFNode>>& path
) {
    event.phase = LFEventPhase::Bubble;

    // From parent of target to root (reverse order, excluding target)
    for (int i = (int)path.size() - 2; i >= 0; --i) {
        if (event.propagationStopped) break;

        auto node = path[i];
        event.currentTarget = node;
        invokeListener(node, event);
    }
}

void LFEventDispatcher::bubbleScrollPhase(
    LFScrollEvent& event,
    const std::vector<std::shared_ptr<LFNode>>& path
) {
    event.phase = LFEventPhase::Bubble;

    for (int i = static_cast<int>(path.size()) - 2; i >= 0; --i) {
        if (event.propagationStopped) break;

        auto node = path[i];
        event.currentTarget = node;
        invokeScrollListener(node, event);
    }
}

void LFEventDispatcher::invokeListener(
    std::shared_ptr<LFNode> node,
    LFTouchEvent& event
) {
    if (!node) return;

    if (event.type == LFTouchEventType::Down && !event.changedTouches.empty()) {
        recordTouchParticipants(event.changedTouches.front(), node, event);
    }

    // 1. Dispatch to gesture recognizers (Phase 2)
    const auto& recognizers = node->getGestureRecognizers();
    for (auto& recognizer : recognizers) {
        if (recognizer) {
            recognizer->handleEvent(event);
        }
    }

    // 2. Call basic touch event listeners
    switch (event.type) {
        case LFTouchEventType::Down: {
            auto listener = node->getOnTouchDown();
            if (listener) listener(event);
            break;
        }
        case LFTouchEventType::Move: {
            auto listener = node->getOnTouchMove();
            if (listener) listener(event);
            break;
        }
        case LFTouchEventType::Up: {
            auto listener = node->getOnTouchUp();
            if (listener) listener(event);
            break;
        }
        case LFTouchEventType::Cancel: {
            auto listener = node->getOnTouchCancel();
            if (listener) listener(event);
            break;
        }
    }
}

void LFEventDispatcher::invokeScrollListener(
    std::shared_ptr<LFNode> node,
    LFScrollEvent& event
) {
    if (!node) return;

    auto listener = node->getOnScroll();
    if (listener) {
        listener(event);
    }
}

void LFEventDispatcher::invokeKeyListener(
    std::shared_ptr<LFNode> node,
    LFKeyEvent& event
) {
    if (!node) return;

    switch (event.type) {
        case LFKeyEventType::Down: {
            auto listener = node->getOnKeyDown();
            if (listener) listener(event);
            break;
        }
        case LFKeyEventType::Up: {
            auto listener = node->getOnKeyUp();
            if (listener) listener(event);
            break;
        }
        case LFKeyEventType::Char: {
            auto listener = node->getOnCharInput();
            if (listener) listener(event);
            break;
        }
    }
}


std::vector<std::shared_ptr<LFNode>> LFEventDispatcher::buildEventPath(
    std::shared_ptr<LFNode> root,
    std::shared_ptr<LFNode> target
) {
    std::vector<std::shared_ptr<LFNode>> path;
    if (!root || !target) {
        return path;
    }

    // Build path from target to root
    LFNode* current = target.get();
    while (current) {
        path.push_back(current->shared_from_this());
        if (current == root.get()) {
            break;
        }
        current = current->getParent();
    }

    if (path.empty() || path.back() != root) {
        path.clear();
        return path;
    }

    std::reverse(path.begin(), path.end());
    return path;
}

void LFEventDispatcher::update(double currentTime, std::shared_ptr<LFNode> root) {
    if (!root) return;

    // Recursively update all gesture recognizers in the tree
    updateNodeGestures(root, currentTime);
}

void LFEventDispatcher::updateNodeGestures(std::shared_ptr<LFNode> node, double currentTime) {
    if (!node) return;

    // Update gesture recognizers for this node
    const auto& recognizers = node->getGestureRecognizers();
    for (auto& recognizer : recognizers) {
        if (recognizer) {
            recognizer->update(currentTime);
        }
    }

    // Recursively update children
    const auto& children = node->getChildren();
    for (const auto& child : children) {
        updateNodeGestures(child, currentTime);
    }
}

void LFEventDispatcher::updateHoverTarget(const std::shared_ptr<LFNode>& target) {
    auto previous = m_hoverTarget.lock();
    if (previous == target) return;

    m_hoverTarget = target;
    if (previous) {
        previous->setHoverState(false);
    }
    if (target) {
        target->setHoverState(true);
    }
}
