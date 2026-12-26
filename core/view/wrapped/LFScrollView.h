//
// Created by Chen Tong on 2026/1/26.
//

#ifndef LEAF_LFSCROLLVIEW_H
#define LEAF_LFSCROLLVIEW_H

#include "LFDef.h"
#include "view/layout/LFBox.h"
#include "animation/LFAnimator.h"
#include "gesture/LFGestureRecognizer.h"

/**
 * 滚动容器
 */
class LFScrollView : public LFBox {
public:
    using Ptr = std::shared_ptr<LFScrollView>;
    static Ptr create() = delete;
    static Ptr createVertical();
    static Ptr createHorizontal();

    LFScrollView();
    virtual ~LFScrollView();

    /**
     * 重写 addChild
     * 外部调用的 addChild 实际上是添加到内部的 m_content 容器中
     */
    void addChild(const LFNode::Ptr& child) override;
    // 如果需要往 ScrollView 自身添加（比如悬浮按钮），可以用这个
    void addOverlayChild(const LFNode::Ptr& child, LFBoxAlign align = LFBoxAlign::TopLeft, float offsetX = 0.0, float offsetY = 0.0);

    /**
     * 滚动到指定轴向位置。纵向滚动时 0 表示顶部，横向滚动时 0 表示最左端。
     * @param position 相对于内容起点的偏移量
     * @param animate 是否平滑滚动
     */
    void scrollTo(float position, bool animate = true);

    /**
     * 按逻辑像素滚动，deltaY 大于 0 表示向内容末尾滚动。
     * @return 滚动位置是否发生变化
     */
    bool scrollBy(float delta, bool smooth = false);

    float getScrollPosition() const { return m_scrollPosition; }
    float getScrollX() const { return m_isHorizontal ? m_scrollPosition : 0.0f; }
    float getScrollY() const { return m_isHorizontal ? 0.0f : m_scrollPosition; }
    float getDistanceFromBottom() const;
    bool isHorizontal() const { return m_isHorizontal; }

    void setScrollBarEnabled(bool enabled);
    bool isScrollBarEnabled() const { return m_scrollBarEnabled; }

    void setBounces(bool bounces);
    bool getBounces() const { return m_bounces; }

    void setPreventAncestorScroll(bool enabled);
    bool getPreventAncestorScroll() const { return m_preventAncestorScroll; }

protected:
    void onAfterCalculateLayout() override;

    // 绘制滚动条
    void onDrawOverlay(LFPaint& paint) override;

private:
    void initLayout(const LFNode::Ptr& child);
    void initGestures();
    void initScrollHandling();
    void initAnimator();

    bool shouldParticipateInPan(const LFTouchEvent& event) const;
    LFScrollView* findNestedPriorityScrollView(float x, float y) const;
    bool containsGlobalPoint(float x, float y) const;
    static bool isAncestorOf(const LFScrollView* ancestor, const LFScrollView* node);

    // 核心物理引擎 Tick
    void updatePhysics(float dt);
    void updateSmoothScroll(float dt);
    void stopSmoothScroll();

    // 边界检查与修正
    // 返回值: 目标修正位置（如果不需要修正则返回当前位置）
    float getBoundaryPosition(float targetPosition) const;
    bool isOutOfBounds(float position) const;
    void updateContentTranslation();

    // 内部容器，承载所有子节点
    std::shared_ptr<LFNode> m_content;

    // --- 滚动状态 ---
    bool m_isHorizontal = false;
    float m_scrollPosition = 0.0f; // 当前滚动位置 (通常 <= 0)
    float m_velocity = 0.0f;      // 当前速度 (像素/秒)
    bool m_isDragging = false;    // 是否正在被手指拖拽
    float m_smoothScrollTargetPosition = 0.0f;
    bool m_hasLayout = false;
    float m_lastViewportExtent = 0.0f;
    float m_lastContentExtent = 0.0f;

    // --- 物理参数 ---
    const float FRICTION = 0.92f; // 摩擦系数 (0.0~1.0)
    const float MIN_VELOCITY = 10.0f; // 最小速度阈值
    const float SMOOTH_SCROLL_RESPONSE = 28.0f;
    const float SMOOTH_SCROLL_STOP_DISTANCE = 1.0f;

    // --- 动画控制器 ---
    // 我们使用一个自定义 Animator 来驱动 ScrollView 的物理 tick
    class ScrollPhysicsAnimator : public LFAnimator {
    public:
        using UpdateCallback = std::function<bool(float dt)>;
        void setUpdateCallback(UpdateCallback cb) { m_callback = cb; }
        // 覆盖 tick，不使用标准 Easing，而是由回调决定是否结束
        bool tick(float dt) override {
            if (m_callback) return m_callback(dt);
            return true;
        }
    private:
        UpdateCallback m_callback;
    };
    std::shared_ptr<ScrollPhysicsAnimator> m_animator;
    std::shared_ptr<ScrollPhysicsAnimator> m_smoothScrollAnimator;

    // 弹簧模拟器 (用于回弹)
    LFSpring m_spring;
    bool m_inSpringMode = false; // 当前是否处于回弹接管状态

    // --- 滚动条相关 ---
    float m_scrollbarOpacity = 0.0f;
    std::shared_ptr<LFValueAnimator<float>> m_barFadeAnimator;
    std::shared_ptr<LFValueAnimator<float>> m_barHideDelayAnimator;
    void showScrollbar();
    void scheduleScrollbarHide();
    void hideScrollbar();

    bool m_scrollBarEnabled = true;

    bool m_bounces = true;
    bool m_preventAncestorScroll = false;
};

#endif // LEAF_LFSCROLLVIEW_H
