//
// Created by Chen Tong on 2026/1/21.
// Event System - Event Dispatcher (Phase 1: Basic events, no gestures)
//

#ifndef LEAF_LFEVENTDISPATCHER_H
#define LEAF_LFEVENTDISPATCHER_H

#include "LFEvent.h"
#include "LFHitTest.h"
#include "view/base/LFNode.h"
#include <map>
#include <set>
#include <vector>
#include <memory>
#include <atomic>

class LFGestureRecognizer;

// Event dispatcher (singleton)
// Phase 1: Basic touch event dispatching with capture/target/bubble phases
// Phase 2+ will add gesture recognition
class LFEventDispatcher {
public:
    static LFEventDispatcher& getInstance();

    // Disable copy
    LFEventDispatcher(const LFEventDispatcher&) = delete;
    LFEventDispatcher& operator=(const LFEventDispatcher&) = delete;

    // Dispatch raw touch event
    void dispatchTouchEvent(
        LFTouchEventType type,
        const std::vector<LFTouchPoint>& touches,
        const std::vector<LFTouchID>& changedIDs,
        std::shared_ptr<LFNode> root
    );

    bool dispatchScrollEvent(
        float x,
        float y,
        float deltaX,
        float deltaY,
        uint32_t modifiers,
        std::shared_ptr<LFNode> root,
        LFScrollInputType inputType = LFScrollInputType::Discrete
    );

    void dispatchKeyEvent(LFKeyEventType type, LFKeyCode keyCode, uint32_t modifiers = LFKeyModNone, bool repeat = false);
    void dispatchCharInput(uint32_t codepoint);

    void setFocusedNode(const std::shared_ptr<LFNode>& node);
    void clearFocus(const std::shared_ptr<LFNode>& expectedNode = nullptr);
    std::shared_ptr<LFNode> getFocusedNode() const;
    uint64_t getTextInputFocusRevision() const;
    void reset();

    // Update gesture recognizers (for LongPress timing)
    void update(double currentTime, std::shared_ptr<LFNode> root);

private:
    LFEventDispatcher() = default;
    ~LFEventDispatcher() = default;

    // Event dispatch core flow
    bool performDispatch(LFTouchEvent& event, std::shared_ptr<LFNode> root);
    void performScrollDispatch(LFScrollEvent& event, std::shared_ptr<LFNode> root);

    // Three-phase dispatch
    void capturePhase(LFTouchEvent& event, const std::vector<std::shared_ptr<LFNode>>& path);
    void targetPhase(LFTouchEvent& event, std::shared_ptr<LFNode> target);
    void bubblePhase(LFTouchEvent& event, const std::vector<std::shared_ptr<LFNode>>& path);
    void captureScrollPhase(LFScrollEvent& event, const std::vector<std::shared_ptr<LFNode>>& path);
    void targetScrollPhase(LFScrollEvent& event, std::shared_ptr<LFNode> target);
    void bubbleScrollPhase(LFScrollEvent& event, const std::vector<std::shared_ptr<LFNode>>& path);

    // Invoke node listener
    void invokeListener(
        std::shared_ptr<LFNode> node,
        LFTouchEvent& event
    );
    void invokeScrollListener(
        std::shared_ptr<LFNode> node,
        LFScrollEvent& event
    );

    // Build event path from root to target
    std::vector<std::shared_ptr<LFNode>> buildEventPath(
        std::shared_ptr<LFNode> root,
        std::shared_ptr<LFNode> target
    );

    // Update gesture recognizers recursively
    void updateNodeGestures(std::shared_ptr<LFNode> node, double currentTime);

    void invokeKeyListener(
        std::shared_ptr<LFNode> node,
        LFKeyEvent& event
    );

    void updateHoverTarget(const std::shared_ptr<LFNode>& target);

    struct TouchCapture {
        std::weak_ptr<LFNode> target;
        std::vector<std::weak_ptr<LFNode>> nodes;
        std::vector<std::weak_ptr<LFGestureRecognizer>> recognizers;
    };

    void recordTouchParticipants(
        LFTouchID id,
        const std::shared_ptr<LFNode>& node,
        const LFTouchEvent& event
    );
    void cancelOrphanedTouch(LFTouchID id, const LFTouchEvent& event);

    // Touch point state tracking
    std::map<LFTouchID, std::weak_ptr<LFNode>> m_touchTargets;  // Touch point → target node
    std::map<LFTouchID, TouchCapture> m_touchCaptures;
    std::set<LFTouchID> m_draggedTouches;
    std::map<LFTouchID, LFTouchPoint> m_activeTouches;          // Active touch points
    std::weak_ptr<LFNode> m_focusedNode;
    std::weak_ptr<LFNode> m_hoverTarget;
    std::atomic<uint64_t> m_textInputFocusRevision{0};
};

#endif // LEAF_LFEVENTDISPATCHER_H
