#include "AgentPromptProfilesPanel.h"

#include "AgentTheme.h"
#include "KodaSettingsUI.h"
#include "KodaUI.h"
#include "LFEngine.h"
#include "view/base/LFInput.h"
#include "view/base/LFNavigator.h"
#include "view/base/LFPage.h"
#include "view/base/LFText.h"
#include "view/base/LFTextArea.h"
#include "view/layout/LFLinear.h"
#include "view/wrapped/LFButton.h"
#include "view/wrapped/LFScrollView.h"

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace koda_client {

using namespace settings_ui;
using namespace ui;

class AgentPromptProfilesPanel::RoutePage final : public LFPage {
public:
    explicit RoutePage(std::shared_ptr<AgentPromptProfilesPanel> controller)
            : m_controller(std::move(controller)) {
        initPageStyle();
        setBackgroundColor(theme::kBackground);
    }

    void onAppear() override {
        if (m_controller) m_controller->pageAppeared();
    }

private:
    std::shared_ptr<AgentPromptProfilesPanel> m_controller;
};

std::shared_ptr<AgentPromptProfilesPanel> AgentPromptProfilesPanel::create(
        std::shared_ptr<KodaClientStore> store,
        bool mobile,
        std::function<void()> onDismiss) {
    return std::shared_ptr<AgentPromptProfilesPanel>(
            new AgentPromptProfilesPanel(
                    std::move(store),
                    mobile,
                    std::move(onDismiss)));
}

AgentPromptProfilesPanel::AgentPromptProfilesPanel(
        std::shared_ptr<KodaClientStore> store,
        bool mobile,
        std::function<void()> onDismiss)
    : m_store(std::move(store))
    , m_mobile(mobile)
    , m_onDismiss(std::move(onDismiss)) {
}

void AgentPromptProfilesPanel::pushMobileList(
        const std::shared_ptr<LFNavigator>& navigator,
        std::shared_ptr<KodaClientStore> store) {
    if (!navigator || !store) return;
    auto controller = create(std::move(store), true);
    controller->m_pageMode = true;
    controller->m_mode = Mode::List;
    controller->m_loading = true;
    controller->m_navigator = navigator;
    auto page = std::make_shared<RoutePage>(controller);
    controller->m_pageHost = page;
    controller->rebuild();
    navigator->push(page, true);
}

void AgentPromptProfilesPanel::pushMobileProfile(
        const std::shared_ptr<LFNavigator>& navigator,
        std::shared_ptr<KodaClientStore> store,
        const std::string& profileID,
        bool readOnly) {
    if (!navigator || !store) return;
    auto controller = create(std::move(store), true);
    controller->m_pageMode = true;
    controller->m_mode = readOnly ? Mode::View : Mode::Edit;
    controller->m_pendingProfileID = profileID;
    controller->m_pendingReadOnly = readOnly;
    controller->m_selectedID = profileID;
    controller->m_loading = true;
    controller->m_navigator = navigator;
    auto page = std::make_shared<RoutePage>(controller);
    controller->m_pageHost = page;
    controller->rebuild();
    navigator->push(page, true);
}

void AgentPromptProfilesPanel::pushMobileCreate(
        const std::shared_ptr<LFNavigator>& navigator,
        std::shared_ptr<KodaClientStore> store) {
    if (!navigator || !store) return;
    auto controller = create(std::move(store), true);
    controller->m_pageMode = true;
    controller->m_mode = Mode::Edit;
    controller->m_pendingProfileID.clear();
    controller->m_loading = false;
    controller->m_navigator = navigator;
    auto page = std::make_shared<RoutePage>(controller);
    controller->m_pageHost = page;
    controller->rebuild();
    navigator->push(page, true);
}

void AgentPromptProfilesPanel::show() {
    m_pageMode = false;
    if (!m_overlay) {
        m_overlay = LFOverlay::create();
        m_overlay->setModal(true);
        m_overlay->setDismissOnBarrierTap(true);
        m_overlay->setBarrierColor(kModalBarrier);
        m_overlay->setOnDismiss([weak = weak_from_this()]() {
            if (auto self = weak.lock()) {
                if (self->m_onDismiss) self->m_onDismiss();
            }
        });
    }
    m_mode = Mode::List;
    m_loading = true;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    rebuild();
    reload();
}

void AgentPromptProfilesPanel::pageAppeared() {
    if (!m_pageMode) return;
    if (m_mode == Mode::List) {
        reload();
        return;
    }
    if (m_pageInitialized) return;
    m_pageInitialized = true;
    if (m_pendingProfileID.empty()) {
        beginCreate();
    } else {
        openProfile(m_pendingProfileID, m_pendingReadOnly);
    }
}

bool AgentPromptProfilesPanel::isActive() const {
    if (m_pageMode) return !m_pageHost.expired();
    return m_overlay && m_overlay->isShowing();
}

void AgentPromptProfilesPanel::dismissOrPop() {
    if (m_pageMode) {
        auto page = m_pageHost.lock();
        auto navigator = m_navigator.lock();
        if (page && navigator && navigator->getCurrentPage() == page) {
            navigator->pop(true);
        }
        return;
    }
    if (m_overlay) m_overlay->dismiss();
}

void AgentPromptProfilesPanel::mountPageRoot(
        const std::shared_ptr<LFLinear>& root) {
    auto page = m_pageHost.lock();
    if (!page || !root) return;
    const auto children = page->getChildren();
    for (const LFNode::Ptr& child : children) {
        page->removeChild(child);
    }
    page->addChild(root);
}

void AgentPromptProfilesPanel::reload() {
    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->refreshPromptProfiles(
            [weak](bool ok, const std::string& message) mutable {
                auto self = weak.lock();
                if (!self || !self->isActive()) {
                    return;
                }
                self->m_loading = false;
                if (!ok) {
                    self->m_feedbackText = message;
                    self->m_feedbackError = true;
                }
                self->rebuild();
            });
}

void AgentPromptProfilesPanel::openProfile(
        const std::string& profileID,
        bool readOnly) {
    m_mode = readOnly ? Mode::View : Mode::Edit;
    m_selectedID = profileID;
    m_loading = true;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    rebuild();

    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->loadPromptProfile(
            profileID,
            [weak](bool ok,
                   const PromptProfileDetail& profile,
                   const std::string& message) mutable {
                auto self = weak.lock();
                if (!self || !self->isActive()) {
                    return;
                }
                self->m_loading = false;
                if (!ok) {
                    self->m_feedbackText = message;
                    self->m_feedbackError = true;
                    self->rebuild();
                    return;
                }
                self->m_form.name = profile.name;
                self->m_form.description = profile.description;
                self->m_form.systemPrompt = profile.systemPrompt;
                self->m_form.compactionSystemPrompt =
                        profile.compactionSystemPrompt;
                self->m_form.compactionHeadings =
                        profile.compactionHeadings;
                self->rebuild();
            });
}

void AgentPromptProfilesPanel::beginCreate() {
    m_mode = Mode::Edit;
    m_selectedID.clear();
    m_form = {};
    m_form.compactionHeadings = {""};
    m_loading = false;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    rebuild();
}

void AgentPromptProfilesPanel::updateFeedback(
        const std::string& message,
        bool error) {
    m_feedbackText = message;
    m_feedbackError = error;
    if (!m_feedback) return;
    m_feedback->setText(message);
    m_feedback->setTextColor(error ? theme::kDanger : theme::kSuccess);
}

PromptProfileDraft AgentPromptProfilesPanel::draftFromForm() const {
    PromptProfileDraft draft;
    draft.name = trimmed(m_form.name);
    draft.description = trimmed(m_form.description);
    draft.systemPrompt = trimmed(m_form.systemPrompt);
    draft.compactionSystemPrompt =
            trimmed(m_form.compactionSystemPrompt);
    for (const std::string& heading : m_form.compactionHeadings) {
        const std::string value = trimmed(heading);
        if (!value.empty()) draft.compactionHeadings.push_back(value);
    }
    return draft;
}

bool AgentPromptProfilesPanel::validate() const {
    PromptProfileDraft draft = draftFromForm();
    if (draft.name.empty() ||
        draft.name.size() > 80 ||
        draft.description.size() > 500 ||
        draft.systemPrompt.empty() ||
        draft.systemPrompt.size() > 100000 ||
        draft.compactionSystemPrompt.empty() ||
        draft.compactionSystemPrompt.size() > 100000 ||
        draft.compactionHeadings.empty() ||
        draft.compactionHeadings.size() > 12) {
        return false;
    }
    std::unordered_set<std::string> seen;
    for (const std::string& heading : draft.compactionHeadings) {
        if (heading.size() > 100 ||
            heading.find('\n') != std::string::npos ||
            heading.find('\r') != std::string::npos ||
            (!heading.empty() && heading.front() == '#') ||
            !seen.insert(heading).second) {
            return false;
        }
    }
    return true;
}

void AgentPromptProfilesPanel::save() {
    if (m_saving || m_loading) return;
    if (!validate()) {
        updateFeedback(
                "请填写完整、唯一的提示配置内容，摘要标题不要添加 # 前缀",
                true);
        return;
    }
    m_saving = true;
    updateFeedback("正在保存提示配置…", false);
    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->savePromptProfile(
            m_selectedID,
            draftFromForm(),
            [weak](bool ok,
                   const PromptProfileDetail&,
                   const std::string& message) mutable {
                auto self = weak.lock();
                if (!self) return;
                self->m_saving = false;
                if (!ok) {
                    self->updateFeedback(message, true);
                    return;
                }
                self->m_mode = Mode::List;
                self->m_feedbackText = "提示配置已保存";
                self->m_feedbackError = false;
                self->rebuild();
            });
}

void AgentPromptProfilesPanel::removeProfile(
        const std::string& profileID) {
    if (m_deleting || profileID == "coding") return;
    m_deleting = true;
    updateFeedback("正在删除提示配置…", false);
    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->deletePromptProfile(
            profileID,
            [weak](bool ok) {
                auto self = weak.lock();
                if (!self) return;
                self->m_deleting = false;
                if (!ok) {
                    self->updateFeedback("提示配置删除失败", true);
                    return;
                }
                self->m_feedbackText = "提示配置已删除";
                self->m_feedbackError = false;
                self->reload();
            });
}

void AgentPromptProfilesPanel::rebuild() {
    if (!isActive()) return;
    auto panel = makeDialogPanel(m_mobile, 780.0f);
    const std::string title =
            m_mode == Mode::List
                    ? "智能体"
                    : m_mode == Mode::View
                    ? "查看提示配置"
                    : m_selectedID.empty()
                    ? "新建提示配置"
                    : "编辑提示配置";
    m_feedback = makeText(
            m_feedbackText,
            11.5f,
            m_feedbackError ? theme::kDanger : theme::kSuccess);
    std::vector<LFNode::Ptr> headerActions;
    std::function<void()> onBack;
    std::shared_ptr<LFButton> mobileSave;
    if (m_mobile && m_pageMode) {
        onBack = [weak = weak_from_this()]() {
            auto self = weak.lock();
            if (self) self->dismissOrPop();
        };
    }
    if (m_mode == Mode::List) {
        auto create = makeSettingsButton(
                "新建提示配置",
                32.0f,
                m_mobile ? theme::kAccentSoft : theme::kText,
                m_mobile ? theme::kText : 0xFFFFFFFF);
        create->setBorder(
                0.0f,
                m_mobile ? theme::kBorder : 0x00000000);
        if (m_mobile) create->setFontSize(12.0f);
        create->setOnClick(
                [weak = weak_from_this()](LFButton*) {
                    auto self = weak.lock();
                    if (!self) return;
                    if (self->m_pageMode) {
                        pushMobileCreate(
                                self->m_navigator.lock(),
                                self->m_store);
                    } else {
                        self->beginCreate();
                    }
                });
        headerActions.push_back(create);
    } else {
        auto back = makeSettingsButton("返回列表", 32.0f);
        back->setBorder(0.0f, theme::kBorder);
        back->setBackgroundColor(
                LFButtonState::Normal,
                theme::kHover);
        if (m_mobile) back->setFontSize(12.0f);
        onBack = [weak = weak_from_this()]() {
            auto self = weak.lock();
            if (!self) return;
            if (self->m_pageMode) {
                self->dismissOrPop();
                return;
            }
            self->m_mode = Mode::List;
            self->m_feedbackText.clear();
            self->m_feedbackError = false;
            self->rebuild();
        };
        back->setOnClick(
                [onBack](LFButton*) { onBack(); });
        headerActions.push_back(back);
        if (m_mode == Mode::Edit) {
            auto save = makeSettingsButton(
                    m_saving ? "保存中…" : "保存",
                    m_mobile ? 38.0f : 32.0f,
                    m_mobile ? theme::kAccentSoft : theme::kText,
                    m_mobile ? theme::kText : 0xFFFFFFFF);
            save->setBorder(
                    0.0f,
                    m_mobile ? theme::kBorder : 0x00000000);
            if (m_mobile) save->setBorderRadius(10.0f);
            save->setEnabled(!m_saving && !m_loading);
            save->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) self->save();
                    });
            if (m_mobile) {
                mobileSave = save;
            } else {
                headerActions.push_back(save);
            }
        }
    }
    addDialogHeader(
            panel,
            title,
            m_mode == Mode::List
                    ? "提示配置用于主对话和上下文摘要"
                    : "内置编程配置只读，自定义配置可独立维护",
            m_overlay,
            headerActions,
            m_mobile,
            onBack);
    addFeedbackBar(panel, m_feedback);

    std::shared_ptr<LFLinear> content;
    auto scroll = addDialogBody(panel, content);

    if (m_loading) {
        auto loading = makeBlockText(
                "正在读取提示配置…",
                13.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 56.0f);
        content->addChild(loading);
    } else if (m_mode == Mode::List) {
        auto section = addSection(
                content,
                "提示配置",
                "内置“编程”配置不可修改或删除");
        for (const PromptProfileSummary& profile :
             m_store->promptProfiles()) {
            auto item = LFLinear::createHorizontal();
            item->matchParentWidth();
            item->wrapContentHeight();
            item->setPadding(LFLayoutEdge::All, 12.0f);
            item->setGravity(LFAlignment::Start, LFAlignment::Center);
            item->setSpacing(10.0f);
            item->setBackgroundColor(theme::kPanel);
            item->setBorder(1.0f, theme::kBorder);
            item->setBorderRadius(10.0f);
            section->addChild(item);

            auto copy = LFLinear::createVertical();
            copy->setFlexGrow(1.0f);
            copy->setFlexShrink(1.0f);
            copy->wrapContentHeight();
            copy->setSpacing(3.0f);
            std::string name = profile.name;
            if (profile.id == "coding") name += " · 默认";
            auto nameRow = LFLinear::createHorizontal();
            nameRow->matchParentWidth();
            nameRow->wrapContentHeight();
            nameRow->setGravity(LFAlignment::Start, LFAlignment::Center);
            nameRow->setSpacing(7.0f);
            auto nameText = makeText(
                    name,
                    13.0f,
                    theme::kText,
                    LFFontWeight::Medium);
            nameText->setFlexShrink(1.0f);
            nameText->setMaxLines(1);
            nameRow->addChild(nameText);
            if (profile.id == m_store->promptProfileID()) {
                auto selectedTag = makeText(
                        "已选择",
                        10.5f,
                        theme::kSuccess,
                        LFFontWeight::Medium);
                selectedTag->setBackgroundColor(0xFFDCFCE7);
                selectedTag->setBorderRadius(9.0f);
                selectedTag->setPadding(LFLayoutEdge::Horizontal, 7.0f);
                selectedTag->setPadding(LFLayoutEdge::Vertical, 3.0f);
                nameRow->addChild(selectedTag);
            }
            copy->addChild(nameRow);
            copy->addChild(makeBlockText(
                    profile.description.empty()
                            ? "未填写描述"
                            : profile.description,
                    10.5f,
                    theme::kTextFaint));
            item->addChild(copy);

            const bool builtIn = profile.id == "coding";
            if (profile.id != m_store->promptProfileID()) {
                auto select = makeSettingsButton(
                        "选择",
                        30.0f,
                        theme::kHover,
                        theme::kText);
                select->setBorder(0.0f, theme::kBorder);
                select->setEnabled(!m_store->configurationLocked());
                select->setOnClick(
                        [weak = weak_from_this(),
                         id = profile.id](LFButton*) {
                            auto self = weak.lock();
                            if (!self) return;
                            self->m_store->setPromptProfileID(id);
                            self->rebuild();
                        });
                item->addChild(select);
            }
            auto view = makeSettingsButton(
                    builtIn ? "查看" : "编辑",
                    30.0f);
            view->setOnClick(
                    [weak = weak_from_this(),
                     id = profile.id,
                     builtIn](LFButton*) {
                        if (auto self = weak.lock()) {
                            if (self->m_pageMode) {
                                pushMobileProfile(
                                        self->m_navigator.lock(),
                                        self->m_store,
                                        id,
                                        builtIn);
                            } else {
                                self->openProfile(id, builtIn);
                            }
                        }
                    });
            item->addChild(view);

            if (!builtIn) {
                auto remove = makeSettingsButton(
                        "删除",
                        30.0f,
                        theme::kBackground,
                        theme::kDanger);
                remove->setBorder(1.0f, kDangerBorder);
                auto armed = std::make_shared<bool>(false);
                remove->setOnClick(
                        [weak = weak_from_this(),
                         weakButton = std::weak_ptr<LFButton>(remove),
                         id = profile.id,
                         armed](LFButton*) {
                            auto self = weak.lock();
                            auto button = weakButton.lock();
                            if (!self || !button) return;
                            if (!*armed) {
                                *armed = true;
                                button->setText("确认删除");
                                button->setBackgroundColor(
                                        LFButtonState::Normal,
                                        theme::kDanger);
                                button->setTextColor(0xFFFFFFFF);
                                button->setBorder(0.0f, 0x00000000);
                                return;
                            }
                            button->setEnabled(false);
                            self->removeProfile(id);
                        });
                item->addChild(remove);
            }
        }
        if (m_store->promptProfiles().empty()) {
            section->addChild(makeBlockText(
                    "正在读取内置提示配置…",
                    11.5f,
                    theme::kTextFaint));
        }
    } else if (m_mode == Mode::View) {
        auto section = addSection(
                content,
                "基本信息",
                "内置配置");
        section->addChild(makeBlockText(
                m_form.name,
                14.0f,
                theme::kText,
                LFFontWeight::Medium));
        section->addChild(makeBlockText(
                m_form.description.empty()
                        ? "未填写描述"
                        : m_form.description,
                11.5f,
                theme::kTextFaint));
        addDivider(content);
        auto promptSection = addSection(content, "系统提示词");
        promptSection->addChild(makeReadonlyBlock(m_form.systemPrompt));
        addDivider(content);
        auto compactionSection =
                addSection(content, "摘要系统提示词");
        compactionSection->addChild(
                makeReadonlyBlock(m_form.compactionSystemPrompt));
        addDivider(content);
        auto headingSection =
                addSection(content, "摘要内容标题");
        for (size_t index = 0;
             index < m_form.compactionHeadings.size();
             ++index) {
            headingSection->addChild(makeBlockText(
                    "## " + m_form.compactionHeadings[index],
                    12.0f,
                    theme::kTextDim));
        }
    } else {
        auto basicSection = addSection(content, "基本信息");
        auto basicGrid = makeGrid(m_mobile);
        auto nameInput = makeInput(
                m_form.name,
                "例如：代码审查");
        nameInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.name = value;
                    }
                });
        basicGrid->addChild(makeField("名称", nameInput));
        auto descriptionInput = makeInput(
                m_form.description,
                "说明这个配置适合什么场景");
        descriptionInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.description = value;
                    }
                });
        basicGrid->addChild(makeField("描述", descriptionInput));
        basicSection->addChild(basicGrid);

        addDivider(content);
        auto systemSection = addSection(
                content,
                "系统提示词",
                "用于主对话 Agent");
        auto systemInput = makeTextArea(
                m_form.systemPrompt,
                "定义角色、工作方式和行为边界",
                m_mobile ? 120.0f : 150.0f);
        systemInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.systemPrompt = value;
                    }
                });
        systemSection->addChild(systemInput);

        addDivider(content);
        auto compactionSection = addSection(
                content,
                "摘要系统提示词",
                "仅用于生成上下文摘要");
        auto compactionInput = makeTextArea(
                m_form.compactionSystemPrompt,
                "定义摘要器角色、场景关注点和信息取舍",
                m_mobile ? 110.0f : 130.0f);
        compactionInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.compactionSystemPrompt = value;
                    }
                });
        compactionSection->addChild(compactionInput);

        addDivider(content);
        auto headingSection =
                addSection(content, "摘要内容标题");
        if (m_form.compactionHeadings.size() < 12) {
            auto addHeading = makeSettingsButton("添加标题", 32.0f);
            addHeading->setAlignSelf(LFAlign::FlexEnd);
            addHeading->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) {
                            self->m_form.compactionHeadings.push_back("");
                            self->rebuild();
                        }
                    });
            headingSection->addChild(addHeading);
        }
        for (size_t index = 0;
             index < m_form.compactionHeadings.size();
             ++index) {
            auto row = LFLinear::createHorizontal();
            row->matchParentWidth();
            row->wrapContentHeight();
            row->setGravity(LFAlignment::Start, LFAlignment::Center);
            row->setSpacing(8.0f);
            headingSection->addChild(row);
            row->addChild(makeText(
                    "##",
                    12.0f,
                    theme::kTextFaint));
            auto headingInput = makeInput(
                    m_form.compactionHeadings[index],
                    "例如：人物状态");
            headingInput->setFlexGrow(1.0f);
            headingInput->setFlexShrink(1.0f);
            headingInput->setOnChange(
                    [weak = weak_from_this(),
                     index](const std::string& value) {
                        auto self = weak.lock();
                        if (!self ||
                            index >=
                                    self->m_form
                                            .compactionHeadings.size()) {
                            return;
                        }
                        self->m_form.compactionHeadings[index] = value;
                    });
            row->addChild(headingInput);
            auto remove = makeSettingsButton(
                    "删除",
                    40.0f,
                    0x00000000,
                    theme::kDanger);
            remove->setBorder(0.0f, 0x00000000);
            remove->setOnClick(
                    [weak = weak_from_this(), index](LFButton*) {
                        auto self = weak.lock();
                        if (!self) return;
                        auto& headings =
                                self->m_form.compactionHeadings;
                        if (index < headings.size()) {
                            headings.erase(
                                    headings.begin() +
                                    static_cast<std::ptrdiff_t>(index));
                        }
                        if (headings.empty()) headings.push_back("");
                        self->rebuild();
                    });
            row->addChild(remove);
        }
    }

    if (mobileSave && !m_loading) {
        auto actions = LFLinear::createHorizontal();
        actions->matchParentWidth();
        actions->wrapContentHeight();
        actions->setGravity(LFAlignment::End, LFAlignment::Center);
        actions->setPadding(LFLayoutEdge::Top, 12.0f);
        actions->addChild(mobileSave);
        content->addChild(actions);
    }

    panel->setOnKeyDown(
            [weak = weak_from_this()](LFKeyEvent& event) {
                if (event.keyCode != LFKeyCode::Escape) return;
                auto self = weak.lock();
                if (!self) return;
                if (self->m_mode != Mode::List) {
                    self->m_mode = Mode::List;
                    self->m_feedbackText.clear();
                    self->m_feedbackError = false;
                    self->rebuild();
                } else if (self->m_overlay) {
                    self->m_overlay->dismiss();
                }
                event.stopPropagation();
            });
    if (m_pageMode) {
        mountPageRoot(panel);
    } else {
        m_overlay->show(panel, LFBoxAlign::Center);
    }
    if (!m_mobile) {
        std::weak_ptr<LFLinear> weakPanel = panel;
        LFEngine::getInstance().addFrameTask([weakPanel]() {
            if (auto target = weakPanel.lock()) target->requestFocus();
            return false;
        });
    }
    scroll->scrollTo(0.0f, false);
}

} // namespace koda_client
