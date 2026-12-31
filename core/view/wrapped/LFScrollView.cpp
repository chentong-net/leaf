//
// Created by Chen Tong on 2026/1/26.
//

#include "LFScrollView.h"
#include "LFGlobalAnimationManager.h"
#include "view/layout/LFLinear.h"

LFScrollView::Ptr LFScrollView::createVertical() {
    auto instance = std::make_shared<LFScrollView>();
    instance->m_isHorizontal = false;

    // 创建内容容器
    auto content = LFLinear::createVertical();
    // 宽度撑满 ScrollView
    content->matchParentWidth();
    // 高度由子元素决定
    content->wrapContentHeight();

    instance->initLayout(content);
    instance->initAnimator();
    instance->initScrollHandling();
    instance->initGestures();

    return instance;
}

LFScrollView::Ptr LFScrollView::createHorizontal() {
    auto instance = std::make_shared<LFScrollView>();
    instance->m_isHorizontal = true;

    auto content = LFLinear::createHorizontal();
    content->wrapContentWidth();
    content->matchParentHeight();

    instance->initLayout(content);
    instance->initAnimator();
    instance->initScrollHandling();
    instance->initGestures();

    return instance;
}

LFScrollView::LFScrollView() {

    // 初始化物理弹簧
    // 质量 m = 1.0
    // 刚度 k = 120.0 (从 70 提回 120，稍微硬一点，回弹更有力)
    // 阻尼 c = 25.0 (临界阻尼约为 22，设为 25 属于过阻尼，确保最后停下来时不震荡)
    m_spring.setPhysicalParameters(1.0, 120.0, 25.0);

    // 初始化物理驱动器
}

LFScrollView::~LFScrollView() {
    if (m_animator) m_animator->stop();
    if (m_smoothScrollAnimator) m_smoothScrollAnimator->stop();
    if (m_barHideDelayAnimator) m_barHideDelayAnimator->stop();
}

void LFScrollView::initLayout(const LFNode::Ptr& content) {
    // 1. 自身作为视口 (Viewport)
    // 开启裁剪，超出部分不显示
    setMasksToBounds(true);
    // 默认撑满父容器
    matchParentWidth();
    matchParentHeight();

    // 2. 创建内容容器 (Content)
    m_content = content;

    // 3. 将 Content 添加到自身 (使用基类方法)
    LFBox::addChild(m_content, LFBoxAlign::TopLeft);
}

void LFScrollView::addChild(const LFNode::Ptr& child) {
    if (!child || !m_content) {
        return;
    }
    m_content->addChild(child);
    child->setPositionType(LFPositionType::Relative);
    child->setPosition(LFLayoutEdge::Right, NAN);
    child->setPosition(LFLayoutEdge::Bottom, NAN);
    child->setTranslatePercent(0, 0);
}

void LFScrollView::addOverlayChild(const LFNode::Ptr& child, LFBoxAlign align, float offsetX, float offsetY) {
    LFBox::addChild(child, align, offsetX, offsetY);
}


void LFScrollView::initAnimator() {
    m_animator = std::make_shared<ScrollPhysicsAnimator>();
    std::weak_ptr<LFScrollView> weakSelf = std::static_pointer_cast<LFScrollView>(shared_from_this());
    m_animator->setUpdateCallback([weakSelf](float dt) {
        if (auto self = weakSelf.lock()) {
            self->updatePhysics(dt);
            return self->m_velocity == 0.0f && !self->m_inSpringMode; // 返回 true 结束动画
        }
        return true;
    });

    m_smoothScrollAnimator = std::make_shared<ScrollPhysicsAnimator>();
    m_smoothScrollAnimator->setUpdateCallback([weakSelf](float dt) {
        if (auto self = weakSelf.lock()) {
            self->updateSmoothScroll(dt);
            return !self->m_smoothScrollAnimator->isRunning();
        }
        return true;
    });
}

void LFScrollView::initScrollHandling() {
    std::weak_ptr<LFScrollView> weakSelf =
            std::weak_ptr<LFScrollView>(std::static_pointer_cast<LFScrollView>(shared_from_this()));

    setOnScroll([weakSelf](LFScrollEvent& event) {
        if (event.phase == LFEventPhase::Capture) return;

        auto self = weakSelf.lock();
        if (!self) return;

        const float delta = self->m_isHorizontal ? event.deltaX : event.deltaY;
        if (delta == 0.0f) return;

        const bool smooth = event.inputType == LFScrollInputType::Discrete;
        const bool moved = self->scrollBy(delta, smooth);
        if (moved || self->m_preventAncestorScroll) {
            event.preventDefault();
            event.stopPropagation();
        }
    });
}

void LFScrollView::initGestures() {
    // 注册拖拽手势
    auto weakSelf = std::weak_ptr<LFScrollView>(std::static_pointer_cast<LFScrollView>(shared_from_this()));

    setOnPan(
        // onUpdate
        [weakSelf](const LFPoint& delta, const LFPoint& velocity) {
            auto self = weakSelf.lock();
            if (!self) return;

            // 1. 停止之前的物理动画
            if (self->m_animator->isRunning()) {
                self->m_animator->stop();
            }
            self->m_inSpringMode = false;
            self->m_isDragging = true;
            self->showScrollbar();

            // 2. 计算位移
            float axisDelta = self->m_isHorizontal ? delta.x : delta.y;

            if (!self->m_bounces) {
                // 预测移动后的位置
                float nextPosition = self->m_scrollPosition + axisDelta;
                float boundaryPosition = self->getBoundaryPosition(nextPosition);

                // 如果预测位置越界了，就强行截断位移
                // 让它刚好停在边界上，哪怕手指还在继续往外拉
                if (nextPosition != boundaryPosition) {
                    axisDelta = boundaryPosition - self->m_scrollPosition;
                }
            }

            // 3. 阻尼效果 (Resistance)
            // 模拟 iOS 的非线性阻尼
            else if (self->isOutOfBounds(self->m_scrollPosition)) {
                // 1. 获取当前视口在滚动轴上的尺寸
                float viewportExtent = self->m_isHorizontal
                                       ? self->getLayoutWidth()
                                       : self->getLayoutHeight();
                if (viewportExtent <= 0.0f) {
                    return;
                }
                // 2. 计算越界距离的比例 (越界越远，ratio 越大)
                float ratio = std::abs(self->m_scrollPosition) / viewportExtent;
                // 3. 阻力因子：距离越远，因子越小 (从 0.5 迅速衰减到 0)
                // 这里的 0.55 是基础系数，ratio * 1.5 是衰减速率
                float damping = 0.55f / (1.0f + ratio * 10.0f);

                axisDelta *= damping;
            }

            // 4. 应用位移
            self->m_scrollPosition += axisDelta;
            self->updateContentTranslation();
            self->m_velocity = self->m_isHorizontal ? velocity.x : velocity.y;
        },
        // onStart
        [weakSelf](const LFPoint& delta, const LFPoint& velocity) {
            auto self = weakSelf.lock();
            if (self) {
                // 手指按下，立即停止惯性
                self->stopSmoothScroll();
                self->m_animator->stop();
                self->m_isDragging = true;
                self->m_velocity = 0;
            }
        },
        // onEnd
        [weakSelf](const LFPoint& delta, const LFPoint& velocity) {
            auto self = weakSelf.lock();
            if (!self) return;

            self->m_isDragging = false;
            self->m_velocity = self->m_isHorizontal ? velocity.x : velocity.y;

            // 手指松开，开启物理模拟 (Fling 或 Bounce)
            self->m_animator->start();
            LFGlobalAnimationManager::getInstance().addAnimator(self->m_animator);
        }
    );

    // 限制 Pan 手势只响应当前滚动轴，避免与其他方向的交互竞争。
    if (auto pan = std::dynamic_pointer_cast<LFPanGestureRecognizer>(getGestureRecognizers()[0])) {
        pan->setDirection(
                m_isHorizontal
                ? LFPanGestureRecognizer::PanDirection::Horizontal
                : LFPanGestureRecognizer::PanDirection::Vertical
        );
        std::weak_ptr<LFScrollView> filterWeakSelf = std::static_pointer_cast<LFScrollView>(shared_from_this());
        pan->setEventFilter([filterWeakSelf](const LFTouchEvent& event) {
            auto self = filterWeakSelf.lock();
            return self ? self->shouldParticipateInPan(event) : false;
        });
        pan->setOnPanCancel([weakSelf](const LFPoint&, const LFPoint&) {
            auto self = weakSelf.lock();
            if (!self) return;

            self->m_isDragging = false;
            self->m_velocity = 0.0f;
            self->m_inSpringMode = false;
            self->scheduleScrollbarHide();
            if (self->isOutOfBounds(self->m_scrollPosition) && self->m_animator) {
                self->m_animator->start();
                LFGlobalAnimationManager::getInstance().addAnimator(self->m_animator);
            }
        });
    }
}

void LFScrollView::updatePhysics(float dt) {
    if (m_isDragging) return;

    // 状态 A: 越界回弹 (Spring Mode)
    if (isOutOfBounds(m_scrollPosition)) {
        float targetPosition = getBoundaryPosition(m_scrollPosition);
        if (!m_inSpringMode) {
            // 刚进入回弹状态，初始化弹簧
            m_inSpringMode = true;
            // 撞击能量损耗 (Impact Damping)
            // 当惯性撞上边界时，强制损失 70% 的速度
            // 这样既保留了“冲一下”的动态感，又不会冲出十万八千里
            // 0.3f 是一个经验值，越小越像撞墙，越大越软
            m_velocity *= 0.3f;
            m_spring.setCurrentValue(m_scrollPosition, m_velocity);
            m_spring.setTargetValue(targetPosition);
        }

        // 推进弹簧模拟
        m_scrollPosition = (float)m_spring.advance(dt);
        m_velocity = (float)m_spring.getVelocity();

        // 比之前更加激进的收敛判定
        // 位置阈值 < 0.1f (极高精度，消除回弹不到位)
        // 速度阈值 < 10.0f (允许稍快时截断，消除最后阶段的磨蹭感)
        if (std::abs(m_scrollPosition - targetPosition) < 0.1f &&
            std::abs(m_velocity) < 10.0f) {
            // 强制归位
            m_spring.setCurrentValue(targetPosition, 0.0f);
            m_scrollPosition = targetPosition;
            m_velocity = 0.0f;
        }

        // 检查是否静止
        // 注意：如果 LFSpring 没有 isAtRest，可以用位置和速度阈值代替
        if (m_spring.isAtRest()) {
            m_scrollPosition = targetPosition; // 修正到精确值
            m_velocity = 0;
            m_inSpringMode = false;
            m_animator->stop(); // 结束动画
            hideScrollbar();
        }
    }
    // 状态 B: 惯性滑动 (Fling Mode)
    else {
        m_inSpringMode = false;

        // 摩擦力衰减公式: v = v * pow(friction, dt * 60)
        // 简单起见使用线性近似
        float frictionFactor = std::pow(FRICTION, dt * 60.0f); // 60fps基准
        m_velocity *= frictionFactor;

        float nextPosition = m_scrollPosition + m_velocity * dt;

        // 检查：如果禁用了回弹 且 下一步会越界
        if (!m_bounces && isOutOfBounds(nextPosition)) {
            // 1. 强制吸附到边界
            m_scrollPosition = getBoundaryPosition(nextPosition);
            // 2. 像撞墙一样，速度瞬间清零
            m_velocity = 0;
            // 3. 立即停止动画
            m_animator->stop();
            hideScrollbar();
        } else {
            // 正常移动
            m_scrollPosition = nextPosition;

            // 正常停止条件 (速度过小)
            if (std::abs(m_velocity) < MIN_VELOCITY) {
                m_velocity = 0;
                m_animator->stop();
                hideScrollbar();
            }
        }

        // 特殊情况：Fling 过程中冲出了边界
        // 下一帧会自动进入 Spring Mode
    }

    // 应用最终位置
    updateContentTranslation();
}

float LFScrollView::getBoundaryPosition(float targetPosition) const {
    float viewportExtent = m_isHorizontal ? getLayoutWidth() : getLayoutHeight();
    float contentExtent = m_isHorizontal
                          ? m_content->getLayoutWidth()
                          : m_content->getLayoutHeight();

    // 1. 内容比视口小：不允许滚动，强制吸附起点 (0)
    if (contentExtent <= viewportExtent) {
        return 0.0f;
    }

    // 2. 起点边界检查
    if (targetPosition > 0) {
        return 0.0f;
    }

    // 3. 终点边界检查。滚动位置为负数，最小值为内容与视口尺寸之差。
    float minScroll = -(contentExtent - viewportExtent);
    if (targetPosition < minScroll) {
        return minScroll;
    }

    return targetPosition;
}

float LFScrollView::getDistanceFromBottom() const {
    if (!m_content) return 0.0f;
    const float viewportExtent =
            m_isHorizontal ? getLayoutWidth() : getLayoutHeight();
    const float contentExtent = m_isHorizontal
            ? m_content->getLayoutWidth()
            : m_content->getLayoutHeight();
    if (contentExtent <= viewportExtent) return 0.0f;
    const float bottomPosition = -(contentExtent - viewportExtent);
    return std::max(0.0f, m_scrollPosition - bottomPosition);
}

bool LFScrollView::isOutOfBounds(float position) const {
    return position != getBoundaryPosition(position);
}

void LFScrollView::onAfterCalculateLayout() {
    LFBox::onAfterCalculateLayout();
    if (!m_content) {
        return;
    }

    constexpr float kBottomAnchorTolerance = 1.0f;
    constexpr float kViewportChangeTolerance = 0.5f;
    const float viewportExtent =
            m_isHorizontal ? getLayoutWidth() : getLayoutHeight();
    const float contentExtent = m_isHorizontal
            ? m_content->getLayoutWidth()
            : m_content->getLayoutHeight();
    const float previousBottom = m_lastContentExtent > m_lastViewportExtent
            ? -(m_lastContentExtent - m_lastViewportExtent)
            : 0.0f;
    // A scroll view whose previous viewport was collapsed to zero (for example a
    // dropdown option panel while hidden) has no meaningful bottom position.
    // Treating it as "at bottom" would jump to the end of the options as soon as
    // the panel becomes visible.
    const bool hadVisibleViewport =
            m_lastViewportExtent > kViewportChangeTolerance;
    const bool wasAtBottom = m_hasLayout && hadVisibleViewport &&
            std::abs(m_scrollPosition - previousBottom) <=
                    kBottomAnchorTolerance;
    const bool viewportChanged = m_hasLayout &&
            std::abs(viewportExtent - m_lastViewportExtent) >
                    kViewportChangeTolerance;

    float targetPosition = getBoundaryPosition(m_scrollPosition);
    if (wasAtBottom && viewportChanged && !m_isDragging) {
        targetPosition = contentExtent > viewportExtent
                ? -(contentExtent - viewportExtent)
                : 0.0f;
    }

    if (targetPosition != m_scrollPosition) {
        if (m_animator && m_animator->isRunning()) {
            m_animator->stop();
        }
        if (m_smoothScrollAnimator && m_smoothScrollAnimator->isRunning()) {
            m_smoothScrollAnimator->stop();
        }
        m_scrollPosition = targetPosition;
        m_smoothScrollTargetPosition = targetPosition;
        m_velocity = 0.0f;
        m_inSpringMode = false;
        updateContentTranslation();
    }

    m_lastViewportExtent = viewportExtent;
    m_lastContentExtent = contentExtent;
    m_hasLayout = true;
}

void LFScrollView::scrollTo(float position, bool animate) {
    if (m_animator && m_animator->isRunning()) {
        m_animator->stop();
    }
    stopSmoothScroll();
    m_isDragging = false;
    m_inSpringMode = false;
    m_velocity = 0.0f;

    const float targetPosition = getBoundaryPosition(position);
    m_smoothScrollTargetPosition = targetPosition;
    if (!animate || std::abs(targetPosition - m_scrollPosition) <= SMOOTH_SCROLL_STOP_DISTANCE) {
        m_scrollPosition = targetPosition;
        updateContentTranslation();
        return;
    }

    showScrollbar();
    scheduleScrollbarHide();
    m_smoothScrollAnimator->start();
    LFGlobalAnimationManager::getInstance().addAnimator(m_smoothScrollAnimator);
}

bool LFScrollView::scrollBy(float delta, bool smooth) {
    if (delta == 0.0f) return false;

    if (m_animator && m_animator->isRunning()) {
        m_animator->stop();
    }
    m_isDragging = false;
    m_inSpringMode = false;
    m_velocity = 0.0f;

    if (!smooth) {
        stopSmoothScroll();

        const float nextPosition = getBoundaryPosition(m_scrollPosition - delta);
        if (nextPosition == m_scrollPosition) {
            return false;
        }

        m_scrollPosition = nextPosition;
        m_smoothScrollTargetPosition = m_scrollPosition;
        updateContentTranslation();
        showScrollbar();
        scheduleScrollbarHide();
        return true;
    }

    if (!m_smoothScrollAnimator->isRunning()) {
        m_smoothScrollTargetPosition = m_scrollPosition;
    }

    const float nextTargetPosition =
            getBoundaryPosition(m_smoothScrollTargetPosition - delta);
    if (nextTargetPosition == m_smoothScrollTargetPosition) {
        return false;
    }

    m_smoothScrollTargetPosition = nextTargetPosition;
    showScrollbar();
    scheduleScrollbarHide();

    if (!m_smoothScrollAnimator->isRunning()) {
        m_smoothScrollAnimator->start();
        LFGlobalAnimationManager::getInstance().addAnimator(m_smoothScrollAnimator);
    }

    return true;
}

void LFScrollView::updateSmoothScroll(float dt) {
    const float distance = m_smoothScrollTargetPosition - m_scrollPosition;
    if (std::abs(distance) <= SMOOTH_SCROLL_STOP_DISTANCE) {
        m_scrollPosition = m_smoothScrollTargetPosition;
        updateContentTranslation();
        m_smoothScrollAnimator->stop();
        return;
    }

    const float factor = std::min(1.0f, dt * SMOOTH_SCROLL_RESPONSE);
    m_scrollPosition += distance * factor;
    updateContentTranslation();
}

void LFScrollView::stopSmoothScroll() {
    if (m_smoothScrollAnimator && m_smoothScrollAnimator->isRunning()) {
        m_smoothScrollAnimator->stop();
    }
    m_smoothScrollTargetPosition = m_scrollPosition;
}

void LFScrollView::updateContentTranslation() {
    if (!m_content) {
        return;
    }
    if (m_isHorizontal) {
        m_content->setTranslate(m_scrollPosition, 0.0f);
    } else {
        m_content->setTranslate(0.0f, m_scrollPosition);
    }
}

// ==========================================
// 滚动条绘制
// ==========================================

void LFScrollView::setScrollBarEnabled(bool enabled) {
    if (m_scrollBarEnabled == enabled) return;
    m_scrollBarEnabled = enabled;

    // 如果被关闭，立即隐藏当前可能正在显示的滚动条
    if (!enabled) {
        m_scrollbarOpacity = 0.0f;
        if (m_barFadeAnimator && m_barFadeAnimator->isRunning()) {
            m_barFadeAnimator->stop();
        }
        if (m_barHideDelayAnimator && m_barHideDelayAnimator->isRunning()) {
            m_barHideDelayAnimator->stop();
        }
        markDirty(); // 触发重绘以清除残影
    }
}

void LFScrollView::setBounces(bool bounces) {
    m_bounces = bounces;
}

void LFScrollView::setPreventAncestorScroll(bool enabled) {
    m_preventAncestorScroll = enabled;
}

bool LFScrollView::shouldParticipateInPan(const LFTouchEvent& event) const {
    const auto* touch = event.getPrimaryTouch();
    if (!touch) return true;

    auto* blocker = findNestedPriorityScrollView(touch->x, touch->y);
    if (!blocker || blocker == this) return true;

    return !isAncestorOf(this, blocker);
}

LFScrollView* LFScrollView::findNestedPriorityScrollView(float x, float y) const {
    auto walk = [&](const LFNode* node, auto&& selfRef) -> LFScrollView* {
        if (!node || !node->isVisible() || node->getOpacity() <= 0.0f ||
            !node->isHitTestEnabled()) {
            return nullptr;
        }

        for (const auto& child : node->getChildren()) {
            if (!child) continue;

            if (auto scroll = dynamic_cast<LFScrollView*>(child.get())) {
                if (scroll != this &&
                    scroll->getPreventAncestorScroll() &&
                    scroll->isVisible() &&
                    scroll->containsGlobalPoint(x, y)) {
                    return scroll;
                }
            }

            if (auto nested = selfRef(child.get(), selfRef)) {
                return nested;
            }
        }

        return nullptr;
    };

    return walk(this, walk);
}

bool LFScrollView::containsGlobalPoint(float x, float y) const {
    float localX = 0.0f;
    float localY = 0.0f;
    if (!convertWindowPointToLocal(x, y, localX, localY)) {
        return false;
    }
    return localX >= 0.0f && localX <= getLayoutWidth() &&
           localY >= 0.0f && localY <= getLayoutHeight();
}

bool LFScrollView::isAncestorOf(const LFScrollView* ancestor, const LFScrollView* node) {
    if (!ancestor || !node) return false;

    const LFNode* current = node;
    while (current) {
        if (current == ancestor) {
            return true;
        }
        current = current->getParent();
    }
    return false;
}

void LFScrollView::onDrawOverlay(LFPaint& paint) {
    if (!m_scrollBarEnabled) return;
    if (m_scrollbarOpacity <= 0) return;

    float viewH = getLayoutHeight();
    float viewW = getLayoutWidth();
    float contentW = m_content->getLayoutWidth();
    float contentH = m_content->getLayoutHeight();
    float viewportExtent = m_isHorizontal ? viewW : viewH;
    float contentExtent = m_isHorizontal ? contentW : contentH;

    if (contentExtent <= viewportExtent) return; // 内容不够长，不显示滚动条

    // 滚动条参数
    float barThickness = 4.0f;
    float edgePadding = 2.0f;

    // 计算滚动条长度 (比例)
    float ratio = viewportExtent / contentExtent;
    float barLength = viewportExtent * ratio;

    // 限制最小长度，防止太短看不到
    barLength = std::max(barLength, 20.0f);

    // 计算滚动条位置
    float maxScroll = contentExtent - viewportExtent; // 正数
    float scrollProgress = std::clamp(-m_scrollPosition / maxScroll, 0.0f, 1.0f);

    float trackSpace = viewportExtent - barLength;
    float barPosition = scrollProgress * trackSpace;

    // 视觉修正：弹簧越界时，滚动条会缩短，这里简单处理让它跟随
    // 如果需要更高级的 iOS 效果(越界缩短)，可以进一步计算

    paint.pushState();
    paint.setOpacity(m_scrollbarOpacity);

    LFDrawRect barRect;
    if (m_isHorizontal) {
        barRect = {
                barPosition,
                viewH - barThickness - edgePadding,
                barLength,
                barThickness
        };
    } else {
        barRect = {
                viewW - barThickness - edgePadding,
                barPosition,
                barThickness,
                barLength
        };
    }
    paint.drawRoundedRect(barRect, barThickness / 2.0f, 0xB4646464);

    paint.popState();
}

void LFScrollView::showScrollbar() {
    if (!m_scrollBarEnabled) return;
    m_scrollbarOpacity = 1.0f;
    if (m_barFadeAnimator) {
        m_barFadeAnimator->stop();
    }
    if (m_barHideDelayAnimator) {
        m_barHideDelayAnimator->stop();
    }
    markDirty(); // 触发重绘以显示
}

void LFScrollView::scheduleScrollbarHide() {
    if (!m_scrollBarEnabled || m_scrollbarOpacity <= 0.0f) return;

    if (m_barHideDelayAnimator && m_barHideDelayAnimator->isRunning()) {
        m_barHideDelayAnimator->stop();
    }

    auto delayAnimator = LFValueAnimator<float>::of(0.0f, 0.0f);
    delayAnimator->setStartDelay(0.8f);
    delayAnimator->setDuration(0.001f);
    m_barHideDelayAnimator = delayAnimator;

    std::weak_ptr<LFScrollView> weakSelf =
            std::weak_ptr<LFScrollView>(std::static_pointer_cast<LFScrollView>(shared_from_this()));
    delayAnimator->setOnEnd([weakSelf]() {
        if (auto self = weakSelf.lock()) {
            self->m_barHideDelayAnimator.reset();
            self->hideScrollbar();
        }
    });

    delayAnimator->start();
    LFGlobalAnimationManager::getInstance().addAnimator(delayAnimator);
}

void LFScrollView::hideScrollbar() {
    // 淡出动画
    if (!m_scrollBarEnabled) return;
    if (m_scrollbarOpacity <= 0) return;

    if (m_barHideDelayAnimator && m_barHideDelayAnimator->isRunning()) {
        m_barHideDelayAnimator->stop();
    }

    m_barFadeAnimator = LFValueAnimator<float>::of(m_scrollbarOpacity, 0.0f);
    m_barFadeAnimator->setDuration(0.3f);

    std::weak_ptr<LFScrollView> weakSelf = std::static_pointer_cast<LFScrollView>(shared_from_this());
    m_barFadeAnimator->addUpdateListener([weakSelf](const float& val) {
        if (auto self = weakSelf.lock()) {
            self->m_scrollbarOpacity = val;
            self->markDirty(); // 重绘
        }
    });

    m_barFadeAnimator->start();
    LFGlobalAnimationManager::getInstance().addAnimator(m_barFadeAnimator);
}
