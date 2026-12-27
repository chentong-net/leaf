#include "IndexPage.h"

#include "LFI18n.h"
#include "view/base/LFText.h"
#include "view/layout/LFLinear.h"
#include "view/wrapped/LFButton.h"
#include "view/wrapped/LFScrollView.h"

#include <utility>

IndexPage::Ptr IndexPage::create() {
    Ptr page(new IndexPage());
    page->build();
    return page;
}

void IndexPage::addEntry(const std::string& labelKey, Action action) {
    auto button = LFButton::create();
    button->matchParentWidth();
    button->setHeight(62.0f);
    button->setBackgroundColor(LFButtonState::Normal, 0xFFFFFFFF);
    button->setBackgroundColor(LFButtonState::Pressed, 0xFFE4E4E7);
    button->setTextColor(0xFF18181B);
    button->setBorder(1.0f, 0xFFD4D4D8);
    button->setBorderRadius(14.0f);
    button->setFontSize(17.0f);
    button->setFontWeight(LFFontWeight::Medium);
    button->setOnClick(
            [action = std::move(action)](LFButton*) { action(); });
    m_content->addChild(button);
    m_entries.emplace_back(labelKey, std::move(button));
}

void IndexPage::build() {
    setBackgroundColor(0xFFF5F7FB);

    auto scroll = LFScrollView::createVertical();
    scroll->matchParentWidth();
    scroll->matchParentHeight();
    scroll->setBackgroundColor(0xFFF5F7FB);
    addChild(scroll);

    m_content = LFLinear::createVertical();
    m_content->setWidthPercent(100.0f);
    m_content->setMaxWidth(560.0f);
    m_content->setAlignSelf(LFAlign::Center);
    m_content->wrapContentHeight();
    m_content->setPadding(LFLayoutEdge::Horizontal, 22.0f);
    m_content->setPadding(LFLayoutEdge::Top, 28.0f);
    m_content->setPadding(LFLayoutEdge::Bottom, 28.0f);
    m_content->setSpacing(12.0f);
    scroll->addChild(m_content);

    m_title = std::make_shared<LFText>();
    m_title->matchParentWidth();
    m_title->wrapContentHeight();
    m_title->setFontSize(27.0f);
    m_title->setFontWeight(LFFontWeight::SemiBold);
    m_title->setTextColor(0xFF18181B);
    m_title->setMargin(LFLayoutEdge::Bottom, 10.0f);
    m_content->addChild(m_title);

    std::weak_ptr<LFNode> weakSelf = weak_from_this();
    LFI18n::initialize([weakSelf](bool ready) {
        if (!ready) return;
        if (auto self = std::dynamic_pointer_cast<IndexPage>(
                    weakSelf.lock())) {
            self->refreshTexts();
        }
    });
    refreshTexts();
}

void IndexPage::onAppear() {
    refreshTexts();
}

void IndexPage::refreshTexts() {
    if (!LFI18n::isReady()) return;
    m_title->setText(LFI18n::get("examples.title"));
    for (auto& [key, button] : m_entries) {
        button->setText(LFI18n::get(key));
    }
}
