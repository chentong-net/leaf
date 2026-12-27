#include "KodaClientPage.h"

#include "AgentTheme.h"
#include "KodaUI.h"
#include "LFMarkdownParser.h"
#include "LFMarkdownRenderer.h"
#include "text/LFTextLayout.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

namespace koda_client {

namespace {

using namespace ui;

constexpr uint32_t kLinkBlue = 0xFF2563EB;
constexpr uint32_t kUserBubble = 0xFFFAFAFA;
constexpr float kAssistantPartSpacing = 16.0f;
constexpr float kReasoningHeaderHeight = 32.0f;
constexpr float kReasoningAccentHeight = 18.0f;
constexpr float kReasoningExpandedBottomPadding = 8.0f;
constexpr float kMarkdownTopOpticalInset = 8.0f;
constexpr float kMarkdownBottomOpticalInset = 1.0f;
constexpr uint32_t kSelectedOptionBackground = 0xFFF0FDF4;

std::string contentText(const std::vector<Content>& contents) {
    std::string value;
    for (const Content& content : contents) {
        std::string item;
        if (content.type == "text") {
            item = content.text;
        } else {
            item = "[附件 ";
            item += !content.name.empty()
                    ? content.name
                    : (!content.mime.empty() ? content.mime : content.type);
            item += "]";
        }
        if (item.empty()) continue;
        if (!value.empty()) value += "\n";
        value += item;
    }
    return value;
}

std::string toolOutputText(const ToolState& state) {
    const std::string content = contentText(state.content);
    if (!content.empty()) return content;
    if (!state.outputJson.empty()) return state.outputJson;
    if (!state.error.empty()) return state.error;
    return state.status == "pending" ? "执行中…" : "（工具执行完成，没有输出）";
}

LFMarkdownTheme markdownTheme() {
    LFMarkdownTheme markdown;
    markdown.backgroundColor = theme::kBackground;
    markdown.textColor = theme::kText;
    markdown.boldTextColor = theme::kText;
    markdown.italicTextColor = theme::kTextDim;
    markdown.headingColor = theme::kText;
    markdown.linkColor = kLinkBlue;
    markdown.codeTextColor = theme::kText;
    markdown.inlineCodeTextColor = 0xFFBE123C;
    markdown.inlineCodeBackgroundColor = theme::kCodeBackground;
    markdown.codeBlockBackgroundColor = theme::kCodeBackground;
    markdown.quoteBackgroundColor = theme::kPanel;
    markdown.quoteBarColor = theme::kBorderStrong;
    markdown.tableBorderColor = theme::kBorder;
    markdown.tableHeaderBackgroundColor = theme::kPanel;
    markdown.tableBodyBackgroundColor = theme::kBackground;
    markdown.dividerColor = theme::kBorder;
    markdown.headingFontSizes = {20.0f, 17.0f, 15.0f, 14.0f, 14.0f, 14.0f};
    markdown.bodyFontSize = 14.0f;
    markdown.codeFontSize = 12.5f;
    markdown.lineHeight = 1.62f;
    markdown.contentPadding = 0.0f;
    markdown.blockSpacing = 12.0f;
    markdown.headingSpacing = 8.0f;
    markdown.listItemSpacing = 7.0f;
    markdown.quoteBlockSpacing = 5.0f;
    return markdown;
}

LFNode::Ptr createMarkdown(const std::string& markdown) {
    auto host = LFLinear::createVertical();
    host->matchParentWidth();
    host->wrapContentHeight();

    LFMarkdownView::LinkCallback onLinkTap =
            [](const std::string& destination) {
                LF_LOGI("Agent client link: %s", destination.c_str());
            };
    LFMarkdownTheme markdownThemeValue = markdownTheme();
    LFMarkdownRenderer renderer(markdownThemeValue, onLinkTap);
    host->addChild(renderer.render(LFMarkdownParser::parse(markdown)));
    return host;
}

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
    if (maxGraphemes == 0 ||
        LFGraphemeCount(value) <= maxGraphemes) {
        return value;
    }
    const size_t keep = maxGraphemes > 1 ? maxGraphemes - 1 : 0;
    size_t offset = 0;
    for (size_t index = 0; index < keep; ++index) {
        const size_t next = LFNextGraphemeBoundary(value, offset);
        if (next <= offset) break;
        offset = next;
    }
    return value.substr(0, offset) + "…";
}

std::string taskPhaseLabel(const std::string& phase) {
    if (phase == "clarify") return "澄清需求";
    if (phase == "investigate") return "调查代码";
    if (phase == "plan") return "整理计划";
    if (phase == "execute") return "执行修改";
    if (phase == "finalize") return "收尾总结";
    if (phase == "blocked") return "遇到阻塞";
    return phase;
}

std::string taskOutcomeLabel(const std::string& status) {
    if (status == "success") return "已完成";
    if (status == "partial") return "部分完成";
    if (status == "blocked") return "已阻塞";
    if (status == "cancelled") return "已取消";
    return status;
}

} // namespace

void KodaClientPage::refreshThread() {
    if (m_scrollSessionID != m_store->currentSessionID()) {
        m_scrollSessionID = m_store->currentSessionID();
        m_threadPinnedToBottom = true;
    } else if (m_threadScroll &&
               !m_threadContent->getChildren().empty()) {
        m_threadPinnedToBottom =
                m_threadScroll->getDistanceFromBottom() < 96.0f;
    }
    const bool emptyConversation =
            !m_store->loading() &&
            !m_store->loadingConversation() &&
            m_store->activeWorkspace() != nullptr &&
            m_store->messages().empty();
    m_topFiller->setDisplay(
            emptyConversation ? LFDisplay::Flex : LFDisplay::None);
    m_topFiller->setVisible(emptyConversation);
    m_bottomFiller->setDisplay(
            emptyConversation ? LFDisplay::Flex : LFDisplay::None);
    m_bottomFiller->setVisible(emptyConversation);
    m_emptyLanding->setDisplay(
            emptyConversation ? LFDisplay::Flex : LFDisplay::None);
    m_emptyLanding->setVisible(emptyConversation);
    m_threadScroll->setDisplay(
            emptyConversation ? LFDisplay::None : LFDisplay::Flex);
    m_threadScroll->setVisible(!emptyConversation);
    m_threadScroll->setFlexGrow(emptyConversation ? 0.0f : 1.0f);

    if (m_store->loading()) {
        clearMessageViews();
        auto loading = makeBlockText(
                "正在启动 Koda Server…",
                15.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 72.0f);
        m_threadContent->addChild(loading);
        scheduleThreadScrollToBottom();
        return;
    }

    if (!m_store->activeWorkspace()) {
        clearMessageViews();
        auto title = makeBlockText(
                "还没有工作区",
                26.0f,
                theme::kText,
                LFFontWeight::SemiBold);
        title->setTextHAlign(LFTextHAlign::Center);
        title->setMargin(LFLayoutEdge::Top, 80.0f);
        m_threadContent->addChild(title);

        auto hint = makeBlockText(
                "请先在设置中添加一个工作区。",
                14.0f,
                theme::kTextDim);
        hint->setTextHAlign(LFTextHAlign::Center);
        hint->setMargin(LFLayoutEdge::Top, 10.0f);
        m_threadContent->addChild(hint);

        auto button = makeButton(
                "添加工作区",
                36.0f,
                theme::kPanel,
                theme::kText);
        button->setWidth(136.0f);
        button->setAlignSelf(LFAlign::Center);
        button->setMargin(LFLayoutEdge::Top, 20.0f);
        button->setOnClick([weak = weak_from_this()](LFButton*) {
            if (auto self = weak.lock()) self->showSettings();
        });
        m_threadContent->addChild(button);
        return;
    }

    if (m_store->loadingConversation()) {
        clearMessageViews();
        auto loading = makeBlockText(
                "正在加载会话…",
                14.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 70.0f);
        m_threadContent->addChild(loading);
        return;
    }

    if (m_store->messages().empty()) {
        clearMessageViews();
        return;
    }

    const std::string sessionID = m_store->currentSessionID();
    const ConversationInvalidation invalidation =
            m_store->takeConversationInvalidation();
    const std::unordered_set<std::string> dirtyMessageIDs(
            invalidation.messageIDs.begin(),
            invalidation.messageIDs.end());
    const bool rebuildAll =
            invalidation.full ||
            m_messageViewSessionID != sessionID ||
            m_messageViews.empty();

    if (rebuildAll) {
        clearMessageViews();
    }

    std::vector<std::string> messageIDs;
    std::vector<LFNode::Ptr> messageViews;
    messageIDs.reserve(m_store->messages().size());
    messageViews.reserve(m_store->messages().size());

    for (const Message& message : m_store->messages()) {
        auto existing = m_messageViews.find(message.id);
        if (existing == m_messageViews.end()) {
            existing = m_messageViews.emplace(
                    message.id,
                    createMessageViewState(message)).first;
        } else if (
                dirtyMessageIDs.find(message.id) != dirtyMessageIDs.end()) {
            updateMessageViewState(existing->second, message);
        }
        messageIDs.push_back(message.id);
        messageViews.push_back(existing->second.root);
    }

    const std::unordered_set<std::string> activeMessageIDs(
            messageIDs.begin(),
            messageIDs.end());
    for (auto it = m_messageViews.begin(); it != m_messageViews.end();) {
        if (activeMessageIDs.find(it->first) != activeMessageIDs.end()) {
            ++it;
            continue;
        }
        it = m_messageViews.erase(it);
    }
    m_messageViewSessionID = sessionID;

    if (rebuildAll || m_renderedMessageIDs != messageIDs) {
        clearChildren(m_threadContent);
        for (const LFNode::Ptr& view : messageViews) {
            m_threadContent->addChild(view);
        }
    } else {
        for (size_t index = 0; index < messageViews.size(); ++index) {
            const auto& children = m_threadContent->getChildren();
            if (index < children.size() &&
                children[index] == messageViews[index]) {
                continue;
            }
            if (index < children.size()) {
                m_threadContent->removeChild(children[index]);
            }
            if (messageViews[index]->getParent() != m_threadContent.get()) {
                m_threadContent->insertChild(messageViews[index], index);
            }
        }
    }
    m_renderedMessageIDs = std::move(messageIDs);
    scheduleThreadScrollToBottom();
}

void KodaClientPage::clearMessageViews() {
    if (m_threadContent) {
        clearChildren(m_threadContent);
    }
    m_messageViews.clear();
    m_renderedMessageIDs.clear();
    m_messageViewSessionID.clear();
}

KodaClientPage::MessageViewState KodaClientPage::createMessageViewState(
        const Message& message) {
    MessageViewState state;
    if (message.role == "user") {
        auto group = LFLinear::createVertical();
        group->matchParentWidth();
        group->wrapContentHeight();
        group->setGravity(LFAlignment::Start, LFAlignment::End);
        group->setSpacing(8.0f);
        group->setMargin(LFLayoutEdge::Bottom, 16.0f);

        auto imageRow = LFLinear::createHorizontal();
        imageRow->matchParentWidth();
        imageRow->wrapContentHeight();
        imageRow->setGravity(LFAlignment::End, LFAlignment::Start);
        imageRow->setSpacing(8.0f);
        imageRow->setRowSpacing(8.0f);
        imageRow->setFlexWrap(LFWrap::Wrap);

        auto bubble = LFLinear::createVertical();
        bubble->wrapContentWidth();
        bubble->setMaxWidth(520.0f);
        bubble->wrapContentHeight();
        bubble->setPadding(LFLayoutEdge::Horizontal, 15.0f);
        bubble->setPadding(LFLayoutEdge::Vertical, 9.0f);
        bubble->setSpacing(6.0f);
        bubble->setBackgroundColor(kUserBubble);
        bubble->setBorder(1.0f, theme::kBorder);
        bubble->setBorderRadius(m_mobile ? 18.0f : 6.0f);

        bool hasImages = false;
        bool hasText = false;
        for (const Content& content : message.content) {
            if (content.type == "text" && !content.text.empty()) {
                auto text = makeText(
                        content.text,
                        14.0f,
                        theme::kText);
                text->setMaxWidth(480.0f);
                bubble->addChild(text);
                hasText = true;
            } else {
                hasImages = true;
                const float imageSize = m_mobile ? 80.0f : 96.0f;
                constexpr float imageRadius = 12.0f;
                constexpr float imageBorderWidth = 1.0f;
                auto imageBox = LFBox::create();
                imageBox->setWidth(imageSize);
                imageBox->setHeight(imageSize);
                imageBox->setBackgroundColor(theme::kHover);
                imageBox->setBorder(imageBorderWidth, theme::kBorder);
                imageBox->setBorderRadius(imageRadius);
                imageBox->setMasksToBounds(true);

                const std::string previewPath =
                        m_store->previewPathForContentJson(content.rawJson);
                if (!previewPath.empty()) {
                    auto image = std::make_shared<LFImage>();
                    image->setSrc(previewPath);
                    image->setFit(LFImageFit::Cover);
                    image->matchParentWidth();
                    image->matchParentHeight();
                    image->setBorderRadius(
                            std::max(0.0f, imageRadius - imageBorderWidth));
                    imageBox->addChild(image, LFBoxAlign::MatchParent);
                } else {
                    auto placeholder = makeBlockText(
                            "图片",
                            12.0f,
                            theme::kTextFaint);
                    placeholder->setTextHAlign(LFTextHAlign::Center);
                    imageBox->addChild(placeholder, LFBoxAlign::Center);
                }
                imageRow->addChild(imageBox);
            }
        }
        if (hasImages) {
            group->addChild(imageRow);
        }
        if (hasText) {
            group->addChild(bubble);
        }
        state.root = group;
        return state;
    }

    if (message.role != "assistant") {
        auto hidden = LFBox::create();
        hidden->setDisplay(LFDisplay::None);
        state.root = hidden;
        return state;
    }

    state.assistant = true;
    auto messageView = LFLinear::createVertical();
    messageView->matchParentWidth();
    messageView->wrapContentHeight();
    messageView->setSpacing(kAssistantPartSpacing);
    messageView->setMargin(LFLayoutEdge::Bottom, 18.0f);
    state.root = messageView;

    for (size_t index = 0; index < message.parts.size(); ++index) {
        const Part& part = message.parts[index];
        auto partState = createAssistantPartState(
                message.parts[index],
                message.id + ":" + std::to_string(index));
        messageView->addChild(partState.view);
        state.parts.push_back(std::move(partState));
        if (part.type == "text" && !part.text.empty()) {
            if (index > 0) {
                state.parts.back().view->setMargin(
                        LFLayoutEdge::Top,
                        -kMarkdownTopOpticalInset);
            }
            if (index + 1 < message.parts.size()) {
                state.parts.back().view->setMargin(
                        LFLayoutEdge::Bottom,
                        -kMarkdownBottomOpticalInset);
            }
        }
    }
    if (!message.error.empty()) {
        state.errorView = makeBlockText(
                message.error,
                13.0f,
                theme::kDanger);
        messageView->addChild(state.errorView);
    }
    if (!message.completedAt && m_store->running()) {
        state.generatingView = makeBlockText(
                "正在生成…",
                11.5f,
                theme::kTextFaint);
        messageView->addChild(state.generatingView);
    }
    return state;
}

KodaClientPage::PartViewState KodaClientPage::createAssistantPartState(
        const Part& part,
        const std::string& key) {
    PartViewState state;
    state.key = key;
    state.type = part.type;
    state.view = createAssistantPart(part, key, &state.reasoningBody);
    return state;
}

void KodaClientPage::updateMessageViewState(
        MessageViewState& state,
        const Message& message) {
    if (!state.assistant || message.role != "assistant") {
        state = createMessageViewState(message);
        return;
    }

    auto messageView = std::static_pointer_cast<LFLinear>(state.root);
    std::vector<PartViewState> previousParts = std::move(state.parts);
    std::vector<PartViewState> nextParts;
    nextParts.reserve(message.parts.size());

    for (size_t index = 0; index < message.parts.size(); ++index) {
        const Part& part = message.parts[index];
        const std::string key =
                message.id + ":" + std::to_string(index);
        PartViewState existing;
        bool reusable = index < previousParts.size() &&
                previousParts[index].key == key &&
                previousParts[index].type == part.type;

        if (reusable && part.type == "reasoning") {
            if (auto body = previousParts[index].reasoningBody.lock()) {
                body->setText(part.text);
                nextParts.push_back(previousParts[index]);
                continue;
            }
            reusable = false;
        }

        if (index < previousParts.size()) {
            messageView->removeChild(previousParts[index].view);
        }
        existing = createAssistantPartState(part, key);
        messageView->insertChild(
                existing.view,
                static_cast<uint32_t>(index));
        nextParts.push_back(std::move(existing));
    }

    for (size_t index = message.parts.size();
         index < previousParts.size();
         ++index) {
        messageView->removeChild(previousParts[index].view);
    }
    state.parts = std::move(nextParts);

    const bool needsError = !message.error.empty();
    if (needsError) {
        if (!state.errorView) {
            state.errorView = makeBlockText(
                    message.error,
                    13.0f,
                    theme::kDanger);
            messageView->insertChild(
                    state.errorView,
                    static_cast<uint32_t>(state.parts.size()));
        } else {
            state.errorView->setText(message.error);
        }
    } else if (state.errorView) {
        messageView->removeChild(state.errorView);
        state.errorView.reset();
    }

    const bool needsGenerating =
            !message.completedAt && m_store->running();
    if (needsGenerating) {
        if (!state.generatingView) {
            state.generatingView = makeBlockText(
                    "正在生成…",
                    11.5f,
                    theme::kTextFaint);
            messageView->addChild(state.generatingView);
        }
    } else if (state.generatingView) {
        messageView->removeChild(state.generatingView);
        state.generatingView.reset();
    }

    for (size_t index = 0; index < state.parts.size(); ++index) {
        const Part& part = message.parts[index];
        auto& view = state.parts[index].view;
        if (part.type == "text" && !part.text.empty()) {
            view->setMargin(
                    LFLayoutEdge::Top,
                    index > 0 ? -kMarkdownTopOpticalInset : NAN);
            view->setMargin(
                    LFLayoutEdge::Bottom,
                    index + 1 < message.parts.size()
                            ? -kMarkdownBottomOpticalInset
                            : NAN);
        }
    }
}

LFNode::Ptr KodaClientPage::createAssistantPart(
        const Part& part,
        const std::string& key,
        std::weak_ptr<LFText>* reasoningBody) {
    if (part.type == "text") {
        return part.text.empty()
                ? LFBox::create()
                : createMarkdown(part.text);
    }
    if (part.type == "reasoning") {
        return createReasoningCard(part, key, reasoningBody);
    }
    if (part.type == "tool") {
        return createToolCard(part, key);
    }
    if (part.type == "file") {
        return makeBlockText(
                "附件：" +
                        (!part.name.empty()
                                 ? part.name
                                 : (!part.mime.empty()
                                            ? part.mime
                                            : std::string("文件"))),
                12.5f,
                theme::kTextDim);
    }
    return LFBox::create();
}

LFNode::Ptr KodaClientPage::createReasoningCard(
        const Part& part,
        const std::string& key,
        std::weak_ptr<LFText>* reasoningBody) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setSpacing(4.0f);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(kReasoningHeaderHeight);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    auto accent = LFBox::create();
    accent->setWidth(2.0f);
    accent->setHeight(kReasoningAccentHeight);
    accent->setBorderRadius(1.0f);
    accent->setBackgroundColor(theme::kBorderStrong);
    header->addChild(accent);

    auto label = makeText(
            "思考过程",
            12.5f,
            theme::kTextDim,
            LFFontWeight::Medium);
    label->setFlexGrow(1.0f);
    header->addChild(label);

    const bool expanded = m_expandedDetailKeys.find(key) !=
            m_expandedDetailKeys.end();
    auto toggle = makeButton(
            expanded ? "收起" : "展开",
            30.0f,
            0x00000000,
            theme::kTextDim);
    toggle->setWidth(56.0f);
    toggle->setBorder(0.0f, 0x00000000);
    toggle->setFontSize(12.0f);
    toggle->setPadding(LFLayoutEdge::Horizontal, 6.0f);
    header->addChild(toggle);

    auto body = makeBlockText(
            part.text,
            12.5f,
            theme::kTextDim);
    if (reasoningBody) *reasoningBody = body;
    body->setPadding(LFLayoutEdge::Horizontal, 10.0f);
    body->setPadding(
            LFLayoutEdge::Bottom,
            kReasoningExpandedBottomPadding);
    body->setVisible(expanded);
    body->setDisplay(expanded ? LFDisplay::Flex : LFDisplay::None);
    card->addChild(body);

    std::weak_ptr<LFLinear> weakCard = card;
    auto updateOpticalSpacing = [weakCard](bool expandedValue) {
        auto card = weakCard.lock();
        if (!card) return;
        const float bottomInset = expandedValue
                ? kReasoningExpandedBottomPadding
                : (kReasoningHeaderHeight - kReasoningAccentHeight) * 0.5f;
        card->setMargin(LFLayoutEdge::Bottom, -bottomInset);
    };
    updateOpticalSpacing(expanded);

    std::weak_ptr<LFNode> weakBody = body;
    std::weak_ptr<LFButton> weakToggle = toggle;
    toggle->setOnClick(
            [weak = weak_from_this(),
             key,
             weakBody,
             weakToggle,
             updateOpticalSpacing](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto toggle = weakToggle.lock();
                if (!toggle) return;
                auto body = weakBody.lock();
                if (!body) return;
                const bool next = self->m_expandedDetailKeys.find(key) ==
                        self->m_expandedDetailKeys.end();
                if (next) {
                    self->m_expandedDetailKeys.insert(key);
                } else {
                    self->m_expandedDetailKeys.erase(key);
                }
                body->setVisible(next);
                body->setDisplay(next ? LFDisplay::Flex : LFDisplay::None);
                updateOpticalSpacing(next);
                toggle->setText(next ? "收起" : "展开");
            });
    return card;
}

LFNode::Ptr KodaClientPage::createToolCard(
        const Part& part,
        const std::string& key) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setBackgroundColor(theme::kBackground);
    card->setBorder(1.0f, theme::kBorder);
    card->setBorderRadius(12.0f);
    card->setMasksToBounds(true);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(42.0f);
    header->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    const bool pending = part.toolState.status == "pending";
    const bool error = part.toolState.status == "error";

    const std::string status = pending
            ? "执行中"
            : (error ? "失败" : "成功");
    header->addChild(makeText(
            status,
            11.5f,
            pending
                    ? theme::kTextDim
                    : (error ? theme::kDanger : theme::kSuccess),
            LFFontWeight::Medium));

    auto name = makeText(
            part.name.empty() ? "未知工具" : part.name,
            12.5f,
            theme::kText,
            LFFontWeight::SemiBold);
    name->setFlexShrink(0.0f);
    name->setMaxLines(1);
    header->addChild(name);

    auto summary = makeText(
            part.inputJson.empty()
                    ? "无输入参数"
                    : truncatedText(part.inputJson, 64),
            11.0f,
            theme::kTextFaint);
    summary->setFlexGrow(1.0f);
    summary->setFlexShrink(1.0f);
    summary->setMaxLines(1);
    header->addChild(summary);

    const bool expanded = m_expandedDetailKeys.find(key) !=
            m_expandedDetailKeys.end();
    auto toggle = makeButton(
            expanded ? "收起" : "展开",
            30.0f,
            0x00000000,
            theme::kTextDim);
    toggle->setWidth(56.0f);
    toggle->setBorder(0.0f, 0x00000000);
    toggle->setFontSize(12.0f);
    toggle->setPadding(LFLayoutEdge::Horizontal, 6.0f);
    header->addChild(toggle);

    auto body = LFLinear::createVertical();
    body->matchParentWidth();
    body->wrapContentHeight();
    body->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    body->setPadding(LFLayoutEdge::Bottom, 11.0f);
    body->setVisible(expanded);
    body->setDisplay(expanded ? LFDisplay::Flex : LFDisplay::None);

    auto fullInput = makeBlockText(
            part.inputJson.empty() ? "无输入参数" : "输入：" + part.inputJson,
            11.5f,
            theme::kTextFaint);
    fullInput->setMaxLines(3);
    body->addChild(fullInput);

    auto output = makeBlockText(
            toolOutputText(part.toolState),
            11.5f,
            error ? theme::kDanger : theme::kTextDim);
    body->addChild(output);
    if (!part.toolState.outputPaths.empty()) {
        std::string paths = "输出路径：";
        for (size_t index = 0; index < part.toolState.outputPaths.size(); ++index) {
            if (index > 0) paths += "、";
            paths += part.toolState.outputPaths[index];
        }
        body->addChild(makeBlockText(paths, 11.0f, theme::kTextFaint));
    }
    if (!part.toolState.changedPaths.empty()) {
        std::string paths = "修改文件：";
        for (size_t index = 0; index < part.toolState.changedPaths.size(); ++index) {
            if (index > 0) paths += "、";
            paths += part.toolState.changedPaths[index];
        }
        body->addChild(makeBlockText(paths, 11.0f, theme::kTextFaint));
    }
    card->addChild(body);

    header->setOnHoverChange([weakHeader = std::weak_ptr<LFNode>(header)](bool hovered) {
        if (auto target = weakHeader.lock()) {
            target->setBackgroundColor(
                    hovered ? theme::kHover : 0x00000000);
        }
    });
    std::weak_ptr<LFButton> weakToggle = toggle;
    toggle->setOnClick(
            [weak = weak_from_this(),
             key,
             body,
             weakToggle](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto toggle = weakToggle.lock();
                if (!toggle) return;
                const bool next = self->m_expandedDetailKeys.find(key) ==
                        self->m_expandedDetailKeys.end();
                if (next) {
                    self->m_expandedDetailKeys.insert(key);
                } else {
                    self->m_expandedDetailKeys.erase(key);
                }
                body->setVisible(next);
                body->setDisplay(next ? LFDisplay::Flex : LFDisplay::None);
                toggle->setText(next ? "收起" : "展开");
            });
    return card;
}

void KodaClientPage::refreshInteractions() {
    clearChildren(m_interactionHost);
    clearChildren(m_taskHost);
    bool hasTaskContent = false;
    bool hasInteractionContent = false;
    const bool hasQuestions = !m_store->questions().empty();

    const Session* session = m_store->currentSession();
    if (m_taskExpansionSessionID != m_store->currentSessionID()) {
        m_taskExpansionSessionID = m_store->currentSessionID();
        m_taskExpanded = true;
        m_expandedDetailKeys.clear();
    }
    if (!m_mobile &&
        !hasQuestions &&
        (m_store->task() ||
         (session && !session->todos.empty())) &&
        m_store->currentSessionID().size() > 0) {
        LFNode::Ptr task = createTaskCard();
        if (task) {
            m_taskHost->addChild(task);
            hasTaskContent = true;
        }
    }

    for (const PermissionRequest& request : m_store->permissions()) {
        m_interactionHost->addChild(createPermissionCard(request));
        hasInteractionContent = true;
    }
    for (const QuestionRequest& request : m_store->questions()) {
        m_interactionHost->addChild(createQuestionCard(request));
        hasInteractionContent = true;
    }

    m_taskHost->setDisplay(
            hasTaskContent ? LFDisplay::Flex : LFDisplay::None);
    m_taskHost->setVisible(hasTaskContent);
    m_interactionHost->setDisplay(
            hasInteractionContent ? LFDisplay::Flex : LFDisplay::None);
    m_interactionHost->setVisible(hasInteractionContent);
    m_interactionScroll->setDisplay(
            hasInteractionContent ? LFDisplay::Flex : LFDisplay::None);
    m_interactionScroll->setVisible(hasInteractionContent);
    m_composerHost->setDisplay(
            hasQuestions ? LFDisplay::None : LFDisplay::Flex);
    m_composerHost->setVisible(!hasQuestions);
}

LFNode::Ptr KodaClientPage::createTaskCard() {
    const Session* session = m_store->currentSession();
    const std::optional<TaskState>& task = m_store->task();

    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    card->setPadding(LFLayoutEdge::Top, 8.0f);
    card->setPadding(LFLayoutEdge::Bottom, 12.0f);
    card->setSpacing(8.0f);
    card->setBackgroundColor(theme::kPanel);
    card->setBorder(
            1.0f,
            task && task->outcome &&
                            task->outcome->status == "success"
                    ? 0xFFCCE8D4
                    : theme::kBorderStrong);
    card->setBorderRadius(12.0f);
    card->setMargin(LFLayoutEdge::Bottom, 10.0f);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->wrapContentHeight();
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    auto heading = makeText(
            "任务进度",
            12.5f,
            theme::kText,
            LFFontWeight::SemiBold);
    header->addChild(heading);

    if (task) {
        if (!task->phase.empty()) {
            header->addChild(makeText(
                    taskPhaseLabel(task->phase),
                    11.0f,
                    theme::kTextDim));
        }
        auto spacer = LFBox::create();
        spacer->setFlexGrow(1.0f);
        spacer->setMinWidth(1.0f);
        header->addChild(spacer);
        const long long checkpointSteps =
                task->budget.checkpointSteps > 0
                ? task->budget.checkpointSteps
                : task->budget.totalSteps;
        header->addChild(makeText(
                std::to_string(task->budget.usedSteps) +
                        " / " +
                        std::to_string(checkpointSteps),
                11.0f,
                theme::kTextFaint));
    } else {
        auto spacer = LFBox::create();
        spacer->setFlexGrow(1.0f);
        spacer->setMinWidth(1.0f);
        header->addChild(spacer);
    }

    auto toggle = makeButton(
            m_taskExpanded ? "收起" : "展开",
            28.0f,
            0x00000000,
            theme::kTextDim);
    toggle->setWidth(52.0f);
    toggle->setBorder(0.0f, 0x00000000);
    toggle->setFontSize(11.5f);
    toggle->setPadding(LFLayoutEdge::Horizontal, 6.0f);
    std::weak_ptr<LFButton> weakToggle = toggle;
    toggle->setOnClick(
            [weak = weak_from_this(), weakToggle](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto toggle = weakToggle.lock();
                if (!toggle) return;
                self->m_taskExpanded = !self->m_taskExpanded;
                toggle->setText(
                        self->m_taskExpanded ? "收起" : "展开");
                self->refreshInteractions();
            });
    header->addChild(toggle);

    if (!m_taskExpanded) return card;

    if (session && !session->todos.empty()) {
        const size_t visibleTodos = std::min<size_t>(
                session->todos.size(),
                6);
        for (size_t todoIndex = 0;
             todoIndex < visibleTodos;
             ++todoIndex) {
            const Todo& todo = session->todos[todoIndex];
            std::string marker = "待处理";
            if (todo.status == "completed") marker = "已完成";
            else if (todo.status == "in_progress") marker = "进行中";
            card->addChild(makeBlockText(
                    marker + "：" +
                            truncatedText(todo.content, 180),
                    11.5f,
                    todo.status == "completed"
                            ? theme::kTextFaint
                            : theme::kTextDim));
        }
        if (session->todos.size() > visibleTodos) {
            card->addChild(makeBlockText(
                    "另有 " +
                            std::to_string(
                                    session->todos.size() -
                                    visibleTodos) +
                            " 项待办",
                    11.0f,
                    theme::kTextFaint));
        }
    }

    if (task) {
        std::string metadata =
                "修改文件 " +
                std::to_string(task->changedPaths.size()) +
                " 个 · 累计步骤 " +
                std::to_string(task->budget.totalSteps);
        if (task->outcome) {
            metadata += " · " + taskOutcomeLabel(task->outcome->status);
        }
        card->addChild(makeBlockText(
                metadata,
                11.0f,
                theme::kTextFaint));

        if (!task->changedPaths.empty()) {
            std::string paths;
            const size_t visible = std::min<size_t>(
                    task->changedPaths.size(),
                    5);
            for (size_t index = 0; index < visible; ++index) {
                if (index > 0) paths += "、";
                paths += truncatedText(
                        task->changedPaths[index],
                        120);
            }
            if (task->changedPaths.size() > visible) {
                paths += " 等 " +
                        std::to_string(task->changedPaths.size()) +
                        " 个文件";
            }
            card->addChild(makeBlockText(
                    "修改：" + paths,
                    10.5f,
                    theme::kTextFaint));
        }

        if (task->outcome && !task->outcome->remaining.empty()) {
            std::string remaining;
            for (size_t index = 0;
                 index < task->outcome->remaining.size();
                 ++index) {
                if (index > 0) remaining += "；";
                remaining += task->outcome->remaining[index];
            }
            card->addChild(makeBlockText(
                    "剩余：" + remaining,
                    11.0f,
                    theme::kWarning));
        }
    }
    return card;
}

LFNode::Ptr KodaClientPage::createPermissionCard(
        const PermissionRequest& request) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    card->setPadding(LFLayoutEdge::Vertical, 14.0f);
    card->setSpacing(7.0f);
    card->setBackgroundColor(theme::kBackground);
    card->setBorder(1.0f, theme::kBorderStrong);
    card->setBorderRadius(11.0f);
    card->setMargin(LFLayoutEdge::Bottom, 10.0f);

    card->addChild(makeBlockText(
            "需要你的授权",
            14.0f,
            theme::kText,
            LFFontWeight::SemiBold));
    card->addChild(makeBlockText(
            request.action,
            12.5f,
            theme::kTextDim));

    for (const std::string& resource : request.resources) {
        auto resourceBox = LFBox::create();
        resourceBox->matchParentWidth();
        resourceBox->wrapContentHeight();
        resourceBox->setPadding(LFLayoutEdge::Horizontal, 7.0f);
        resourceBox->setPadding(LFLayoutEdge::Vertical, 4.0f);
        resourceBox->setBackgroundColor(theme::kCodeBackground);
        resourceBox->setBorderRadius(5.0f);
        resourceBox->addChild(makeBlockText(
                resource,
                11.5f,
                theme::kTextDim));
        card->addChild(resourceBox);
    }

    auto actions = LFLinear::createHorizontal();
    actions->matchParentWidth();
    actions->wrapContentHeight();
    actions->setGravity(LFAlignment::End, LFAlignment::Center);
    actions->setSpacing(8.0f);
    card->addChild(actions);

    auto allowOnce = makeButton("仅本次允许");
    allowOnce->setWidth(112.0f);
    allowOnce->setOnClick(
            [store = m_store, id = request.id](LFButton*) {
                store->replyPermission(id, "once");
            });
    actions->addChild(allowOnce);

    if (!request.save.empty()) {
        auto always = makeButton("总是允许");
        always->setWidth(96.0f);
        always->setOnClick(
                [store = m_store, id = request.id](LFButton*) {
                    store->replyPermission(id, "always");
                });
        actions->addChild(always);
    }

    auto reject = makeButton(
            "拒绝",
            36.0f,
            theme::kBackground,
            theme::kDanger);
    reject->setBorder(1.0f, 0xFFF0CFCF);
    reject->setWidth(72.0f);
    reject->setOnClick(
            [store = m_store, id = request.id](LFButton*) {
                store->replyPermission(id, "reject", "用户拒绝了该操作");
            });
    actions->addChild(reject);
    return card;
}

LFNode::Ptr KodaClientPage::createQuestionCard(
        const QuestionRequest& request) {
    struct Draft {
        std::vector<std::string> selected;
        std::string custom;
    };

    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    card->setPadding(LFLayoutEdge::Vertical, 14.0f);
    card->setSpacing(10.0f);
    card->setBackgroundColor(theme::kPanel);
    card->setBorder(1.0f, theme::kBorder);
    card->setBorderRadius(11.0f);
    card->setMargin(LFLayoutEdge::Bottom, 10.0f);

    card->addChild(makeBlockText(
            request.source == "checkpoint" ? "执行检查点" : "需要你的确认",
            11.5f,
            kLinkBlue,
            LFFontWeight::SemiBold));
    if (!request.title.empty() && request.title != "需要你的确认") {
        card->addChild(makeBlockText(
                request.title,
                14.0f,
                theme::kText,
                LFFontWeight::SemiBold));
    }

    auto drafts = std::make_shared<std::vector<std::shared_ptr<Draft>>>();
    auto refreshSubmitState =
            std::make_shared<std::function<void()>>();

    for (const Question& question : request.questions) {
        auto draft = std::make_shared<Draft>();
        drafts->push_back(draft);

        auto item = LFLinear::createVertical();
        item->matchParentWidth();
        item->wrapContentHeight();
        item->setSpacing(7.0f);
        item->setMargin(LFLayoutEdge::Top, 2.0f);
        card->addChild(item);

        item->addChild(makeBlockText(
                question.header,
                13.0f,
                theme::kText,
                LFFontWeight::SemiBold));
        item->addChild(makeBlockText(
                question.question,
                13.0f,
                theme::kTextDim));

        std::vector<std::weak_ptr<LFNode>> optionRows;
        for (size_t optionIndex = 0;
             optionIndex < question.options.size();
             ++optionIndex) {
            const QuestionOption& option = question.options[optionIndex];
            auto row = LFLinear::createVertical();
            row->matchParentWidth();
            row->wrapContentHeight();
            row->setPadding(LFLayoutEdge::Horizontal, 10.0f);
            row->setPadding(LFLayoutEdge::Vertical, 7.0f);
            row->setBorder(1.0f, theme::kBorder);
            row->setBorderRadius(8.0f);
            row->setBackgroundColor(0xB3FFFFFF);

            std::string label = option.label;
            if (!option.description.empty()) {
                label += "\n" + option.description;
            }
            auto text = makeBlockText(
                    label,
                    12.5f,
                    theme::kText);
            row->addChild(text);
            optionRows.push_back(row);

            item->addChild(row);
        }

        auto custom = LFInput::create();
        custom->matchParentWidth();
        custom->setHeight(40.0f);
        custom->setFontSize(13.0f);
        custom->setPlaceholder("也可以直接输入其他答案");
        custom->setTextColor(theme::kText);
        custom->setPlaceholderColor(theme::kTextFaint);
        custom->setBackgroundColor(theme::kBackground);
        custom->setBorderRadius(8.0f);
        std::weak_ptr<LFInput> weakCustom = custom;
        custom->setOnChange(
                [draft,
                 multiple = question.multiple,
                 optionRows,
                 refreshSubmitState](
                        const std::string& value) {
                    draft->custom = value;
                    if (!multiple && !trimmed(value).empty()) {
                        draft->selected.clear();
                        for (const auto& weakRow : optionRows) {
                            if (auto row = weakRow.lock()) {
                                row->setBackgroundColor(0xB3FFFFFF);
                                row->setBorder(1.0f, theme::kBorder);
                            }
                        }
                    }
                    if (*refreshSubmitState) (*refreshSubmitState)();
                });
        item->addChild(custom);

        // Rebind option taps to the custom input once it exists.
        for (size_t rowIndex = 0; rowIndex < optionRows.size(); ++rowIndex) {
            const std::string label = question.options[rowIndex].label;
            auto row = optionRows[rowIndex].lock();
            if (!row) continue;
            row->setOnTap(
                    [draft,
                     label,
                     multiple = question.multiple,
                     weakCustom,
                     optionRows,
                     options = question.options,
                     refreshSubmitState](
                            const LFPoint&) {
                        if (multiple) {
                            auto it = std::find(
                                    draft->selected.begin(),
                                    draft->selected.end(),
                                    label);
                            if (it == draft->selected.end()) {
                                draft->selected.push_back(label);
                            } else {
                                draft->selected.erase(it);
                            }
                        } else {
                            draft->selected = {label};
                            draft->custom.clear();
                            if (auto custom = weakCustom.lock()) {
                                custom->setText("");
                            }
                        }
                        for (size_t index = 0;
                             index < optionRows.size();
                             ++index) {
                            const bool selected =
                                    std::find(
                                            draft->selected.begin(),
                                            draft->selected.end(),
                                            options[index].label) !=
                                    draft->selected.end();
                            if (auto row = optionRows[index].lock()) {
                                row->setBackgroundColor(
                                        selected
                                                ? kSelectedOptionBackground
                                                : 0xB3FFFFFF);
                                row->setBorder(
                                        1.0f,
                                        selected
                                                ? theme::kSuccess
                                                : theme::kBorder);
                            }
                        }
                        if (*refreshSubmitState) {
                            (*refreshSubmitState)();
                        }
                    });
        }
    }

    auto errorText = makeBlockText(
            "请回答全部问题",
            11.5f,
            theme::kDanger);
    errorText->setVisible(false);
    errorText->setDisplay(LFDisplay::None);
    card->addChild(errorText);

    auto actions = LFLinear::createHorizontal();
    actions->matchParentWidth();
    actions->wrapContentHeight();
    actions->setGravity(LFAlignment::End, LFAlignment::Center);
    actions->setSpacing(8.0f);
    card->addChild(actions);

    auto stop = makeButton(
            "停止任务",
            36.0f,
            theme::kBackground,
            theme::kDanger);
    stop->setBorder(1.0f, 0xFFF0CFCF);
    stop->setWidth(100.0f);
    stop->setOnClick([store = m_store](LFButton*) {
        store->interrupt();
    });
    actions->addChild(stop);

    auto submit = makeButton(
            "提交回答",
            36.0f,
            theme::kText,
            0xFFFFFFFF);
    submit->setBorder(0.0f, 0x00000000);
    submit->setWidth(100.0f);
    submit->setEnabled(false);
    std::weak_ptr<LFButton> weakSubmit = submit;
    *refreshSubmitState =
            [drafts, questions = request.questions, weakSubmit]() {
                bool allAnswered = true;
                for (size_t index = 0;
                     index < questions.size();
                     ++index) {
                    const Draft& draft = *drafts->at(index);
                    if (draft.selected.empty() &&
                        trimmed(draft.custom).empty()) {
                        allAnswered = false;
                        break;
                    }
                }
                if (auto button = weakSubmit.lock()) {
                    button->setEnabled(allAnswered);
                }
            };
    (*refreshSubmitState)();
    std::weak_ptr<LFButton> weakSubmitForResponse = submit;
    std::weak_ptr<KodaClientStore> weakStore = m_store;
    submit->setOnClick(
            [store = m_store,
             requestID = request.id,
             questions = request.questions,
             drafts,
             errorText,
             weakStore,
             refreshSubmitState,
             weakSubmitForResponse](LFButton*) {
                std::vector<QuestionAnswer> answers;
                for (size_t index = 0; index < questions.size(); ++index) {
                    const auto& draft = *drafts->at(index);
                    const std::string custom = trimmed(draft.custom);
                    if (draft.selected.empty() && custom.empty()) {
                        errorText->setVisible(true);
                        errorText->setDisplay(LFDisplay::Flex);
                        return;
                    }
                    QuestionAnswer answer;
                    answer.questionID = questions[index].id;
                    answer.selected = draft.selected;
                    answer.custom = custom;
                    answers.push_back(std::move(answer));
                }
                errorText->setVisible(false);
                errorText->setDisplay(LFDisplay::None);
                if (auto button = weakSubmitForResponse.lock()) {
                    button->setEnabled(false);
                }
                store->replyQuestion(
                        requestID,
                        answers,
                        [weakStore,
                         refreshSubmitState,
                         errorText](bool ok) {
                            if (ok) return;
                            if (*refreshSubmitState) {
                                (*refreshSubmitState)();
                            }
                            std::string message = "回答提交失败";
                            if (auto store = weakStore.lock()) {
                                if (!store->error().empty()) {
                                    message = store->error();
                                }
                            }
                            errorText->setText(message);
                            errorText->setTextColor(theme::kDanger);
                            errorText->setVisible(true);
                            errorText->setDisplay(LFDisplay::Flex);
                        });
            });
    actions->addChild(submit);
    return card;
}


} // namespace koda_client
