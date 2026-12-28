#include "KodaClientPage.h"

#include "AgentTheme.h"
#include "KodaUI.h"
#include "event/LFEventDispatcher.h"
#include "text/LFTextLayout.h"
#include "text/LFTextWrapRules.h"
#include "view/base/LFImage.h"
#include "view/base/LFNavigator.h"
#include "view/base/LFPage.h"
#include "view/base/LFText.h"
#include "view/layout/LFBox.h"
#include "view/layout/LFLinear.h"
#include "view/wrapped/LFButton.h"
#include "view/wrapped/LFScrollView.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <sstream>
#include <utility>

namespace koda_client {

namespace {

using namespace ui;

std::string compactDirectory(const std::string& directory) {
    const char* home = std::getenv("HOME");
    if (home && *home) {
        const std::string prefix(home);
        if (directory == prefix) return "~";
        if (directory.size() > prefix.size() &&
            directory.compare(0, prefix.size(), prefix) == 0 &&
            directory[prefix.size()] == '/') {
            return "~" + directory.substr(prefix.size());
        }
    }
    return directory;
}

std::string truncatedText(const std::string& value, size_t maxGraphemes) {
    if (maxGraphemes == 0 || LFGraphemeCount(value) <= maxGraphemes) return value;
    const size_t keep = maxGraphemes > 1 ? maxGraphemes - 1 : 0;
    size_t offset = 0;
    for (size_t index = 0; index < keep; ++index) {
        const size_t next = LFNextGraphemeBoundary(value, offset);
        if (next <= offset) break;
        offset = next;
    }
    return value.substr(0, offset) + "…";
}

std::string relativeTime(long long value) {
    if (value <= 0) return {};
    const long long milliseconds = value > 100000000000LL ? value : value * 1000LL;
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    const long long seconds = std::max<long long>(0, (now - milliseconds) / 1000LL);
    if (seconds < 60) return "刚刚";
    if (seconds < 3600) return std::to_string(seconds / 60) + " 分钟前";
    if (seconds < 86400) return std::to_string(seconds / 3600) + " 小时前";
    if (seconds < 172800) return "昨天";
    if (seconds < 604800) return std::to_string(seconds / 86400) + " 天前";
    const std::time_t time = static_cast<std::time_t>(milliseconds / 1000LL);
    const std::tm* local = std::localtime(&time);
    if (!local) return {};
    std::ostringstream output;
    output << (local->tm_mon + 1) << "月" << local->tm_mday << "日";
    return output.str();
}

void setRowHover(const std::shared_ptr<LFNode>& node,
                 uint32_t normal,
                 uint32_t hovered) {
    node->setBackgroundColor(normal);
    node->setOnHoverChange([weakNode = std::weak_ptr<LFNode>(node), normal, hovered](bool hoveredValue) {
        auto target = weakNode.lock();
        if (target) target->setBackgroundColor(hoveredValue ? hovered : normal);
    });
}

std::shared_ptr<LFText> makeDrawerRowText(
        const std::string& value,
        float fontSize,
        uint32_t color,
        LFFontWeight weight) {
    auto text = makeText(value, fontSize, color, weight);
    text->setLineHeight(1.0f);
    text->setHeight(20.0f);
    text->setTextVAlign(LFTextVAlign::Center);
    return text;
}

class KodaMobileNavigationPage final : public LFPage {
public:
    KodaMobileNavigationPage(
            std::shared_ptr<LFLinear> panel,
            float windowWidth,
            float windowHeight)
            : m_panel(std::move(panel)) {
        initPageStyle();
        setBackgroundColor(0x00000000);

        auto root = LFBox::create();
        root->setWidth(windowWidth);
        root->setHeight(windowHeight);

        m_scrim = LFBox::create();
        m_scrim->matchParentWidth();
        m_scrim->matchParentHeight();
        m_scrim->setBackgroundColor(0x4D000000);
        root->addChild(m_scrim, LFBoxAlign::MatchParent);
        root->addChild(m_panel, LFBoxAlign::CenterLeft);
        addChild(root);
    }

    void applyTransitionOffset(float offsetX) override {
        if (m_panel) m_panel->setTranslate(offsetX, 0);
    }

    void setDismissHandler(std::function<void()> handler) {
        m_scrim->setOnTap(
                [handler = std::move(handler)](const LFPoint&) {
                    if (handler) handler();
                });
    }

private:
    std::shared_ptr<LFLinear> m_panel;
    std::shared_ptr<LFBox> m_scrim;
};

} // namespace

void KodaClientPage::refreshSidebar() {
    if (!m_sidebarHost) return;
    clearChildren(m_sidebarHost);

    auto brand = LFLinear::createHorizontal();
    brand->matchParentWidth();
    brand->setHeight(60.0f);
    brand->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    brand->setGravity(LFAlignment::Start, LFAlignment::Center);
    brand->setSpacing(8.0f);
    m_sidebarHost->addChild(brand);

    auto logo = LFBox::create();
    logo->setWidth(30.0f);
    logo->setHeight(30.0f);
    logo->setBackgroundColor(theme::kPanel);
    logo->setBorder(1.0f, theme::kBorder);
    logo->setBorderRadius(8.0f);
    logo->addChild(makeIcon("icon_leaf.png", 18.0f), LFBoxAlign::Center);
    brand->addChild(logo);

    auto brandName = makeText(
            "Koda",
            18.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    brandName->setFlexGrow(1.0f);
    brand->addChild(brandName);

    auto promptProfiles = makeIconButton(
            "icon_smart_toy.png",
            32.0f,
            17.0f,
            0x00000000,
            theme::kHover,
            0x00000000,
            8.0f);
    promptProfiles->setOnClick(
            [weak = weak_from_this()](LFButton*) {
                if (auto self = weak.lock()) {
                    self->showPromptProfiles();
                }
            });
    brand->addChild(promptProfiles);

    auto settingsButton = makeIconButton(
            "icon_settings.png",
            32.0f,
            17.0f,
            0x00000000,
            theme::kHover,
            0x00000000,
            8.0f);
    settingsButton->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->showSettings();
    });
    brand->addChild(settingsButton);

    auto newSessionWrap = LFLinear::createVertical();
    newSessionWrap->matchParentWidth();
    newSessionWrap->wrapContentHeight();
    newSessionWrap->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    newSessionWrap->setPadding(LFLayoutEdge::Top, 10.0f);
    newSessionWrap->setPadding(LFLayoutEdge::Bottom, 12.0f);
    m_sidebarHost->addChild(newSessionWrap);

    auto newSession = LFButton::create();
    newSession->matchParentWidth();
    newSession->setHeight(42.0f);
    newSession->setBackgroundColor(
            LFButtonState::Normal,
            theme::kAccentSoft);
    newSession->setBackgroundColor(
            LFButtonState::Pressed,
            theme::kBorderStrong);
    newSession->setBackgroundColor(
            LFButtonState::Disabled,
            theme::kHover);
    newSession->setBorder(0.0f, theme::kBorder);
    newSession->setBorderRadius(10.0f);
    newSession->setClickEffect(LFClickEffect::None);
    auto newSessionContent = LFLinear::createHorizontal();
    newSessionContent->matchParentWidth();
    newSessionContent->matchParentHeight();
    newSessionContent->setGravity(LFAlignment::Center, LFAlignment::Center);
    newSessionContent->setSpacing(7.0f);
    newSessionContent->addChild(makeIcon("icon_add.png", 17.0f));
    newSessionContent->addChild(makeText(
            "新会话",
            13.5f,
            theme::kText,
            LFFontWeight::Medium));
    newSession->addChild(newSessionContent, LFBoxAlign::MatchParent);
    newSession->matchParentWidth();
    newSession->setOnClick([store = m_store](LFButton*) {
        store->startNewSession();
    });
    if (!m_store->activeWorkspace()) newSession->setEnabled(false);
    newSessionWrap->addChild(newSession);

    auto sectionHeader = LFLinear::createHorizontal();
    sectionHeader->matchParentWidth();
    sectionHeader->setHeight(32.0f);
    sectionHeader->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    sectionHeader->setGravity(LFAlignment::Start, LFAlignment::Center);
    m_sidebarHost->addChild(sectionHeader);

    auto sectionTitle = makeText(
            "工作区",
            12.5f,
            theme::kTextDim,
            LFFontWeight::Medium);
    sectionTitle->setFlexGrow(1.0f);
    sectionHeader->addChild(sectionTitle);

    auto addWorkspace = makeIconButton(
            "icon_add.png",
            32.0f,
            17.0f,
            0x00000000,
            theme::kHover,
            0x00000000,
            8.0f);
    addWorkspace->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->showSettings();
    });
    sectionHeader->addChild(addWorkspace);

    m_sidebarScroll = LFScrollView::createVertical();
    m_sidebarScroll->setFlexGrow(1.0f);
    m_sidebarScroll->setFlexShrink(1.0f);
    m_sidebarScroll->matchParentWidth();
    m_sidebarScroll->setBounces(true);
    m_sidebarHost->addChild(m_sidebarScroll);

    m_sidebarContent = LFLinear::createVertical();
    m_sidebarContent->matchParentWidth();
    m_sidebarContent->wrapContentHeight();
    m_sidebarContent->setPadding(LFLayoutEdge::Horizontal, 10.0f);
    m_sidebarContent->setPadding(LFLayoutEdge::Bottom, 14.0f);
    m_sidebarScroll->addChild(m_sidebarContent);

    if (m_store->loading() && m_store->workspaces().empty()) {
        auto loading = makeBlockText(
                "正在读取工作区…",
                12.5f,
                theme::kTextFaint);
        loading->setPadding(LFLayoutEdge::All, 10.0f);
        m_sidebarContent->addChild(loading);
        return;
    }

    if (m_store->workspaces().empty()) {
        auto empty = makeBlockText(
                "还没有工作区。\n点击右上角按钮添加。",
                12.5f,
                theme::kTextFaint);
        empty->setPadding(LFLayoutEdge::All, 10.0f);
        m_sidebarContent->addChild(empty);
        return;
    }

    for (const Workspace& workspace : m_store->workspaces()) {
        m_sidebarContent->addChild(createWorkspaceRow(workspace));
    }
}

LFNode::Ptr KodaClientPage::createWorkspaceRow(const Workspace& workspace) {
    auto group = LFLinear::createVertical();
    group->matchParentWidth();
    group->wrapContentHeight();
    group->setMargin(LFLayoutEdge::Bottom, 8.0f);

    const bool active = workspace.id == m_store->activeWorkspaceID();
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->setHeight(38.0f);
    row->setPadding(LFLayoutEdge::Horizontal, 10.0f);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(7.0f);
    row->setBorderRadius(10.0f);
    setRowHover(
            row,
            active ? theme::kHover : 0x00000000,
            theme::kHover);
    row->setOnTap([store = m_store, id = workspace.id](const LFPoint&) {
        store->selectWorkspace(id);
    });
    group->addChild(row);

    row->addChild(makeIcon("icon_folder.png", 16.0f));

    auto name = makeText(
            workspace.name,
            13.5f,
            active ? theme::kText : theme::kTextDim,
            active ? LFFontWeight::SemiBold : LFFontWeight::Regular);
    name->setFlexShrink(1.0f);
    name->setMaxLines(1);
    row->addChild(name);

    auto path = makeText(
            "(" +
                    (m_mobile
                            ? std::string("应用内项目")
                            : compactDirectory(workspace.directory)) +
                    ")",
            11.0f,
            theme::kTextFaint);
    path->setFlexShrink(1.0f);
    path->setMaxLines(1);
    row->addChild(path);

    for (const Session& session : m_store->sessions()) {
        if (session.directory == workspace.directory) {
            group->addChild(createSessionRow(session));
        }
    }

    return group;
}

LFNode::Ptr KodaClientPage::createSessionRow(const Session& session) {
    const bool active = session.id == m_store->currentSessionID();
    if (m_mobile) {
        auto card = LFLinear::createHorizontal();
        card->matchParentWidth();
        card->setHeight(46.0f);
        card->setPadding(LFLayoutEdge::Horizontal, 12.0f);
        card->setGravity(LFAlignment::Start, LFAlignment::Center);
        card->setSpacing(8.0f);
        card->setBackgroundColor(active ? theme::kHover : theme::kPanel);
        card->setBorder(
                1.0f,
                active ? theme::kBorderStrong : theme::kBorder);
        card->setBorderRadius(10.0f);
        card->setOnTap(
                [weak = weak_from_this(),
                 store = m_store,
                 id = session.id](const LFPoint&) {
                    store->selectSession(id);
                    auto self = weak.lock();
                    if (!self) return;
                    auto page = self->m_mobileNavigationPage.lock();
                    auto navigator = page ? page->getNavigator() : nullptr;
                    if (page && navigator &&
                        navigator->getCurrentPage() == page) {
                        navigator->pop(true);
                    }
                });
        card->setOnHoverChange(
                [weakCard = std::weak_ptr<LFLinear>(card),
                 active](bool hovered) {
                    if (auto target = weakCard.lock()) {
                        target->setBackgroundColor(
                                hovered || active
                                        ? theme::kHover
                                        : theme::kPanel);
                    }
                });

        auto title = makeText(
                truncatedText(session.title, 24),
                14.0f,
                theme::kText,
                LFFontWeight::SemiBold);
        title->setFlexGrow(1.0f);
        title->setFlexShrink(1.0f);
        title->setMaxLines(1);
        card->addChild(title);

        const std::string time = relativeTime(
                session.updatedAt > 0 ? session.updatedAt : session.createdAt);
        if (!time.empty()) {
            card->addChild(makeText(
                    time,
                    10.5f,
                    theme::kTextFaint,
                    LFFontWeight::Medium));
        }
        return card;
    }

    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->setHeight(34.0f);
    row->setPadding(
            LFLayoutEdge::Left,
            m_mobile ? 12.0f : 34.0f);
    row->setPadding(LFLayoutEdge::Right, 10.0f);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(6.0f);
    row->setBorderRadius(9.0f);
    row->setMargin(LFLayoutEdge::Top, 2.0f);
    setRowHover(
            row,
            active ? theme::kHover : 0x00000000,
            theme::kHover);
    row->setOnTap([store = m_store, id = session.id](const LFPoint&) {
        store->selectSession(id);
    });

    auto title = makeText(
            truncatedText(session.title, 18),
            13.0f,
            active ? theme::kText : theme::kTextDim,
            active ? LFFontWeight::Medium : LFFontWeight::Regular);
    title->setFlexGrow(1.0f);
    title->setFlexShrink(1.0f);
    title->setMaxLines(1);
    row->addChild(title);

    if (session.pinnedAt) {
        row->addChild(makeText(
                "已置顶",
                10.5f,
                theme::kTextFaint));
    }
    return row;
}


void KodaClientPage::showMobileNavigation() {
    if (!m_mobile) return;
    LFEventDispatcher::getInstance().clearFocus();
    auto clientPage = m_page.lock();
    auto navigator = clientPage ? clientPage->getNavigator() : nullptr;
    if (!navigator) return;
    auto closePage = std::make_shared<std::function<void(bool)>>();

    const float windowWidth =
            LFEngine::getInstance().getWindowWidth();
    const float windowHeight =
            LFEngine::getInstance().getWindowHeight();
    auto panel = LFLinear::createVertical();
    panel->setWidth(std::min(320.0f, std::max(280.0f, windowWidth * 0.82f)));
    panel->setHeight(windowHeight);
    panel->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    panel->setPadding(LFLayoutEdge::Top, 16.0f);
    panel->setPadding(LFLayoutEdge::Bottom, 16.0f);
    panel->setSpacing(12.0f);
    panel->setBackgroundColor(theme::kPanel);
    panel->setShadow(6.0f, 0.0f, 28.0f, 0.0f, 0x26000000);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(40.0f);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    panel->addChild(header);

    auto logo = LFBox::create();
    logo->setWidth(30.0f);
    logo->setHeight(30.0f);
    logo->setBackgroundColor(theme::kHover);
    logo->setBorderRadius(8.0f);
    logo->addChild(makeIcon("icon_leaf.png", 18.0f), LFBoxAlign::Center);
    header->addChild(logo);

    auto heading = makeText(
            "Koda",
            18.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    heading->setFlexGrow(1.0f);
    header->addChild(heading);

    auto close = makeIconButton(
            "icon_close.png",
            36.0f,
            18.0f,
            theme::kPanel,
            theme::kHover,
            theme::kBorder,
            9.0f);
    close->setOnClick([closePage](LFButton*) {
        if (*closePage) (*closePage)(true);
    });
    header->addChild(close);

    auto newSession = LFButton::create();
    newSession->matchParentWidth();
    newSession->setHeight(42.0f);
    newSession->setBackgroundColor(LFButtonState::Normal, theme::kAccentSoft);
    newSession->setBackgroundColor(LFButtonState::Pressed, theme::kBorderStrong);
    newSession->setBackgroundColor(LFButtonState::Disabled, theme::kHover);
    newSession->setBorder(0.0f, theme::kBorder);
    newSession->setBorderRadius(10.0f);
    newSession->setClickEffect(LFClickEffect::None);
    newSession->setEnabled(m_store->activeWorkspace() != nullptr);
    newSession->setOnClick([store = m_store, closePage](LFButton*) {
        if (*closePage) (*closePage)(false);
        store->startNewSession();
    });
    auto newSessionContent = LFLinear::createHorizontal();
    newSessionContent->matchParentWidth();
    newSessionContent->matchParentHeight();
    newSessionContent->setGravity(LFAlignment::Center, LFAlignment::Center);
    newSessionContent->setSpacing(7.0f);
    newSessionContent->addChild(makeIcon("icon_add.png", 17.0f));
    newSessionContent->addChild(makeText(
            "新会话",
            13.5f,
            theme::kText,
            LFFontWeight::Medium));
    newSession->addChild(newSessionContent, LFBoxAlign::MatchParent);
    panel->addChild(newSession);

    const Workspace* workspace = m_store->activeWorkspace();
    if (!workspace) {
        panel->addChild(makeBlockText(
                "当前工作区不可用。",
                13.0f,
                theme::kTextFaint));
    } else {
        auto workspaceCard = LFLinear::createVertical();
        workspaceCard->matchParentWidth();
        workspaceCard->wrapContentHeight();
        workspaceCard->setPadding(LFLayoutEdge::All, 12.0f);
        workspaceCard->setSpacing(6.0f);
        workspaceCard->setBackgroundColor(theme::kHover);
        workspaceCard->setBorderRadius(10.0f);
        auto workspaceTitle = LFLinear::createHorizontal();
        workspaceTitle->matchParentWidth();
        workspaceTitle->wrapContentHeight();
        workspaceTitle->setGravity(LFAlignment::Start, LFAlignment::Center);
        workspaceTitle->setSpacing(7.0f);
        workspaceTitle->addChild(makeIcon("icon_folder.png", 16.0f));
        workspaceTitle->addChild(makeText(
                "当前工作区",
                12.0f,
                theme::kText,
                LFFontWeight::Medium));
        workspaceCard->addChild(workspaceTitle);
        auto workspacePath = makeBlockText(
                workspace->directory,
                11.5f,
                theme::kTextDim);
        auto pathWrapRules = std::make_shared<LFTextWrapRules>();
        pathWrapRules->setFallbackDecision(LFTextWrapDecision::Allow);
        workspacePath->setWrapRules(std::move(pathWrapRules));
        workspaceCard->addChild(workspacePath);
        panel->addChild(workspaceCard);

        size_t sessionCount = 0;
        for (const Session& session : m_store->sessions()) {
            if (session.directory == workspace->directory) ++sessionCount;
        }
        auto recentHeader = LFLinear::createHorizontal();
        recentHeader->matchParentWidth();
        recentHeader->wrapContentHeight();
        recentHeader->setGravity(LFAlignment::Start, LFAlignment::Center);
        recentHeader->setSpacing(8.0f);
        auto recentTitle = makeText(
                "最近会话",
                12.0f,
                theme::kTextDim,
                LFFontWeight::Medium);
        recentTitle->setFlexGrow(1.0f);
        recentHeader->addChild(recentTitle);
        recentHeader->addChild(makeText(
                std::to_string(sessionCount),
                11.5f,
                theme::kTextFaint));
        panel->addChild(recentHeader);

        auto scroll = LFScrollView::createVertical();
        scroll->matchParentWidth();
        scroll->setFlexGrow(1.0f);
        scroll->setFlexShrink(1.0f);
        scroll->setFlexBasis(0.0f);
        scroll->setMinHeight(0.0f);
        scroll->setBounces(true);
        panel->addChild(scroll);

        auto content = LFLinear::createVertical();
        content->matchParentWidth();
        content->wrapContentHeight();
        content->setSpacing(8.0f);
        scroll->addChild(content);
        for (const Session& session : m_store->sessions()) {
            if (session.directory != workspace->directory) continue;
            content->addChild(createSessionRow(session));
        }
        if (sessionCount == 0) {
            auto empty = makeBlockText(
                    "还没有会话。",
                    13.0f,
                    theme::kTextFaint);
            empty->setTextHAlign(LFTextHAlign::Center);
            empty->setMargin(LFLayoutEdge::Top, 28.0f);
            content->addChild(empty);
        }
    }

    auto makeNavigationRow = [weak = weak_from_this(), closePage](
                                      const std::string& icon,
                                      const std::string& label,
                                      const std::string& detail,
                                      bool settingsRow) {
        auto button = LFButton::create();
        button->matchParentWidth();
        button->setHeight(44.0f);
        button->setBackgroundColor(LFButtonState::Normal, theme::kPanel);
        button->setBackgroundColor(LFButtonState::Pressed, theme::kHover);
        button->setBorder(0.0f, theme::kBorder);
        button->setBorderRadius(9.0f);
        button->setClickEffect(LFClickEffect::None);
        auto row = LFLinear::createHorizontal();
        row->matchParentWidth();
        row->matchParentHeight();
        row->setPadding(LFLayoutEdge::Horizontal, 8.0f);
        row->setGravity(LFAlignment::Start, LFAlignment::Center);
        row->setSpacing(9.0f);
        row->addChild(makeIcon(icon, 18.0f));
        auto text = makeDrawerRowText(
                label,
                13.5f,
                theme::kText,
                LFFontWeight::Medium);
        text->setFlexGrow(1.0f);
        row->addChild(text);
        if (!detail.empty()) {
            row->addChild(makeDrawerRowText(
                    detail,
                    11.5f,
                    theme::kTextDim,
                    LFFontWeight::Regular));
        }
        row->addChild(makeIcon("icon_chevron_right.png", 16.0f));
        button->addChild(row, LFBoxAlign::MatchParent);
        button->setOnClick(
                [weak, closePage, settingsRow](LFButton*) {
                    auto self = weak.lock();
                    if (!self) return;
                    if (*closePage) (*closePage)(false);
                    if (settingsRow) {
                        self->showSettings();
                    } else {
                        self->showPromptProfiles();
                    }
                });
        return button;
    };

    auto divider = LFBox::create();
    divider->matchParentWidth();
    divider->setHeight(1.0f);
    divider->setBackgroundColor(theme::kBorder);
    panel->addChild(divider);

    std::string profileLabel;
    for (const PromptProfileSummary& profile : m_store->promptProfiles()) {
        if (profile.id == m_store->promptProfileID()) {
            profileLabel = profile.name;
            break;
        }
    }
    panel->addChild(makeNavigationRow(
            "icon_smart_toy.png",
            "智能体",
            profileLabel,
            false));
    panel->addChild(makeNavigationRow(
            "icon_settings.png",
            "设置",
            {},
            true));

    auto page = std::make_shared<KodaMobileNavigationPage>(
            panel,
            windowWidth,
            windowHeight);
    m_mobileNavigationPage = page;
    *closePage = [weakPage = std::weak_ptr<LFPage>(page)](bool animated) {
        auto page = weakPage.lock();
        auto navigator = page ? page->getNavigator() : nullptr;
        if (page && navigator && navigator->getCurrentPage() == page) {
            navigator->pop(animated);
        }
    };
    page->setDismissHandler([closePage]() {
        if (*closePage) (*closePage)(true);
    });
    navigator->push(
            page,
            LFNavigationTransition{
                    LFNavigationDirection::Left,
                    true,
                    0.0f},
            true);
}


} // namespace koda_client
