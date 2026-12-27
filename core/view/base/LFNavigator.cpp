//
// Created by Chen Tong on 2026/1/28.
//

#include "LFNavigator.h"
#include "LFGlobalAnimationManager.h"
#include "animation/LFAnimator.h"

LFNavigator::Ptr LFNavigator::create() {
    auto nav = std::make_shared<LFNavigator>();
    nav->initStyle();
    return nav;
}

LFNavigator::LFNavigator() {
}

LFNavigator::~LFNavigator() {
}

void LFNavigator::initStyle() {
    matchParentWidth();
    matchParentHeight();
    setBackgroundColor(0xFF000000);
    // 开启裁剪，防止页面在动画时飞出屏幕可见
    setMasksToBounds(true);
}

LFPage::Ptr LFNavigator::getCurrentPage() const {
    if (m_stack.empty()) return nullptr;
    return m_stack.back().page;
}

void LFNavigator::push(LFPage::Ptr page, bool animated) {
    push(page, LFNavigationTransition{}, animated);
}

void LFNavigator::push(
        LFPage::Ptr page,
        const LFNavigationTransition& transition,
        bool animated) {
    if (!page) return;
    if (m_isTransitioning) return;
    if (!m_stack.empty() && m_stack.back().page == page) return;

    page->setNavigator(std::static_pointer_cast<LFNavigator>(shared_from_this()));

    LFPage::Ptr oldPage = nullptr;
    if (!m_stack.empty()) {
        oldPage = m_stack.back().page;
    }

    // 利用 LFBox 的绝对定位堆叠特性
    // MatchParent 会自动设置 Left/Top/Right/Bottom = 0
    LFBox::addChild(page, LFBoxAlign::MatchParent);

    m_stack.push_back({page, transition});
    page->onEnter();

    if (animated && oldPage) {
        page->setVisible(true);
        animatePush(oldPage, page, transition);
    } else {
        if (oldPage && !transition.keepPreviousVisible) {
            oldPage->setVisible(false);
            oldPage->onDisappear();
        }
        page->setVisible(true);
        page->setTranslate(0, 0);
        page->onAppear();
    }
}

void LFNavigator::pop(bool animated) {
    if (m_isTransitioning) return;
    if (m_stack.size() <= 1) return;

    const Entry exitEntry = m_stack.back();
    auto exitPage = exitEntry.page;
    auto enterPage = m_stack[m_stack.size() - 2].page;

    m_stack.pop_back();

    exitPage->onExit();

    if (animated) {
        animatePop(exitPage, enterPage, exitEntry.transition);
    } else {
        removeChild(exitPage);
        exitPage->onDisappear();
        // The previous page may have been hidden by an earlier animated push.
        enterPage->setVisible(true);
        enterPage->setTranslate(0, 0);
        enterPage->onAppear();
    }
}

void LFNavigator::replace(LFPage::Ptr page) {
    if (!page || m_isTransitioning) return;

    if (!m_stack.empty()) {
        auto oldPage = m_stack.back().page;
        oldPage->onDisappear();
        oldPage->onExit();
        removeChild(oldPage);
        m_stack.pop_back();
    }

    page->setNavigator(std::static_pointer_cast<LFNavigator>(shared_from_this()));
    LFBox::addChild(page, LFBoxAlign::MatchParent);
    m_stack.push_back({page, LFNavigationTransition{}});
    page->setVisible(true);
    page->setTranslate(0, 0);
    page->onEnter();
    page->onAppear();
}

// ==========================================
// 动画实现
// ==========================================

void LFNavigator::animatePush(
        LFPage::Ptr exitPage,
        LFPage::Ptr enterPage,
        const LFNavigationTransition& transition) {
    m_isTransitioning = true;

    float width = getLayoutWidth();
    if (width <= 0) width = 1080.0f;
    const float direction =
            transition.direction == LFNavigationDirection::Left
                    ? -1.0f
                    : 1.0f;

    enterPage->setTranslate(direction * width, 0);
    exitPage->setTranslate(0, 0);

    auto anim = LFValueAnimator<float>::of(0.0f, 1.0f);
    anim->setDuration(0.35f);
    anim->setEasing(LFEasingType::QuadOut);

    std::weak_ptr<LFPage> weakExit = exitPage;
    std::weak_ptr<LFPage> weakEnter = enterPage;
    std::weak_ptr<LFNavigator> weakSelf =
            std::static_pointer_cast<LFNavigator>(shared_from_this());

    anim->addUpdateListener(
            [weakExit, weakEnter, width, direction, transition](
                    const float& progress) {
                if (auto enter = weakEnter.lock()) {
                    enter->setTranslate(
                            direction * width * (1.0f - progress),
                            0);
                }
                if (auto exit = weakExit.lock()) {
                    exit->setTranslate(
                            -width * transition.previousParallax * progress,
                            0);
                }
            });

    anim->setOnEnd([weakSelf, weakExit, weakEnter, transition]() {
        if (auto self = weakSelf.lock()) {
            self->m_isTransitioning = false;

            if (auto exit = weakExit.lock()) {
                exit->setTranslate(0, 0);
                if (!transition.keepPreviousVisible) {
                    exit->setVisible(false);
                    exit->onDisappear();
                }
            }
            if (auto enter = weakEnter.lock()) {
                enter->setTranslate(0, 0);
                enter->onAppear();
            }
        }
    });

    anim->start();
    LFGlobalAnimationManager::getInstance().addAnimator(anim);
}

void LFNavigator::animatePop(
        LFPage::Ptr exitPage,
        LFPage::Ptr enterPage,
        const LFNavigationTransition& transition) {
    m_isTransitioning = true;

    float width = getLayoutWidth();
    if (width <= 0) width = 1080.0f;
    const float direction =
            transition.direction == LFNavigationDirection::Left
                    ? -1.0f
                    : 1.0f;
    const float enterStartX =
            -width * transition.previousParallax;

    exitPage->setTranslate(0, 0);
    enterPage->setVisible(true);
    enterPage->setTranslate(enterStartX, 0);

    auto anim = LFValueAnimator<float>::of(0.0f, 1.0f);
    anim->setDuration(0.35f);
    anim->setEasing(LFEasingType::QuadOut);

    std::weak_ptr<LFPage> weakExit = exitPage;
    std::weak_ptr<LFPage> weakEnter = enterPage;
    std::weak_ptr<LFNavigator> weakSelf =
            std::static_pointer_cast<LFNavigator>(shared_from_this());

    anim->addUpdateListener(
            [weakExit, weakEnter, width, direction, enterStartX](
                    const float& progress) {
                if (auto exit = weakExit.lock()) {
                    exit->setTranslate(
                            direction * width * progress,
                            0);
                }
                if (auto enter = weakEnter.lock()) {
                    enter->setTranslate(
                            enterStartX * (1.0f - progress),
                            0);
                }
            });

    anim->setOnEnd([weakSelf, weakExit, weakEnter]() {
        if (auto self = weakSelf.lock()) {
            self->m_isTransitioning = false;

            if (auto exit = weakExit.lock()) {
                self->removeChild(exit);
                exit->onDisappear();
            }
            if (auto enter = weakEnter.lock()) {
                enter->setTranslate(0, 0);
                enter->setVisible(true);
                enter->onAppear();
            }
        }
    });

    anim->start();
    LFGlobalAnimationManager::getInstance().addAnimator(anim);
}
