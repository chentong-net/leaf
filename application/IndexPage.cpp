#include "IndexPage.h"

#include "LFI18n.h"
#include "view/base/LFImage.h"
#include "view/base/LFText.h"
#include "view/layout/LFBox.h"
#include "view/layout/LFLinear.h"
#include "view/wrapped/LFButton.h"
#include "view/wrapped/LFScrollView.h"

#include <algorithm>
#include <utility>

#ifndef LEAF_APPLICATION_VERSION
#define LEAF_APPLICATION_VERSION "1.0.0"
#endif

namespace {

constexpr uint32_t kBackground = 0xFFFFFFFF;
constexpr uint32_t kSurface = 0xFFFAFAFA;
constexpr uint32_t kSurfaceContainer = 0xFFF4F4F5;
constexpr uint32_t kBorder = 0xFFE4E4E7;
constexpr uint32_t kText = 0xFF18181B;
constexpr uint32_t kTextMuted = 0xFF52525B;
constexpr float kContentMaxWidth = 560.0f;

std::shared_ptr<LFImage> makeIcon(
        const std::string& path,
        float size) {
    auto image = std::make_shared<LFImage>();
    image->setSrc(path);
    image->setWidth(size);
    image->setHeight(size);
    image->setFit(LFImageFit::Contain);
    return image;
}

std::shared_ptr<LFText> makeText(
        const std::string& value,
        float size,
        uint32_t color,
        LFFontWeight weight) {
    auto text = std::make_shared<LFText>();
    text->setText(value);
    text->setFontSize(size);
    text->setFontWeight(weight);
    text->setTextColor(color);
    text->setLineHeight(1.35f);
    text->wrapContentWidth();
    text->wrapContentHeight();
    return text;
}

} // namespace

IndexPage::Ptr IndexPage::create() {
    Ptr page(new IndexPage());
    page->build();
    return page;
}

void IndexPage::addEntry(
        const std::string& labelKey,
        const std::string& descriptionKey,
        const std::string& iconPath,
        Action action,
        bool featured) {
    auto button = LFButton::create();
    button->matchParentWidth();
    button->setHeight(80.0f);
    button->setBorder(1.0f, kBorder);
    button->setBorderRadius(12.0f);
    button->setBackgroundColor(LFButtonState::Normal, kBackground);
    button->setBackgroundColor(LFButtonState::Pressed, kSurfaceContainer);
    button->setBackgroundColor(LFButtonState::Disabled, kSurface);
    button->setClickEffect(LFClickEffect::None);
    button->setOnClick(
            [action = std::move(action)](LFButton*) {
                if (action) action();
            });
    button->setOnHoverChange(
            [weak = std::weak_ptr<LFButton>(button)](bool hovered) {
                if (auto target = weak.lock()) {
                    target->setBackgroundColor(
                            LFButtonState::Normal,
                            hovered ? kSurface : kBackground);
                }
            });

    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->matchParentHeight();
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(14.0f);
    row->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    button->addChild(row, LFBoxAlign::MatchParent);

    auto iconTile = LFBox::create();
    iconTile->setWidth(44.0f);
    iconTile->setHeight(44.0f);
    iconTile->setBackgroundColor(kSurfaceContainer);
    iconTile->setBorderRadius(10.0f);
    iconTile->addChild(makeIcon(iconPath, 22.0f), LFBoxAlign::Center);
    row->addChild(iconTile);

    auto copy = LFLinear::createVertical();
    copy->setFlexGrow(1.0f);
    copy->setFlexShrink(1.0f);
    copy->wrapContentHeight();
    copy->setSpacing(2.0f);
    row->addChild(copy);

    auto titleRow = LFLinear::createHorizontal();
    titleRow->wrapContentWidth();
    titleRow->wrapContentHeight();
    titleRow->setGravity(LFAlignment::Start, LFAlignment::Center);
    titleRow->setSpacing(7.0f);
    copy->addChild(titleRow);

    auto label = makeText(labelKey, 16.0f, kText, LFFontWeight::SemiBold);
    titleRow->addChild(label);
    if (featured) {
        auto dot = LFBox::create();
        dot->setWidth(7.0f);
        dot->setHeight(7.0f);
        dot->setBorderRadius(4.0f);
        dot->setBackgroundColor(kText);
        titleRow->addChild(dot);
    }

    auto description = makeText(
            descriptionKey,
            13.5f,
            kTextMuted,
            LFFontWeight::Regular);
    description->setMaxLines(2);
    copy->addChild(description);

    row->addChild(makeIcon("icon_chevron_right.png", 18.0f));

    m_entriesHost->addChild(button);
    m_entries.push_back({labelKey, descriptionKey, label, description});
    refreshTexts();
}

void IndexPage::build() {
    setBackgroundColor(kBackground);

    auto root = LFLinear::createVertical();
    root->matchParentWidth();
    root->matchParentHeight();
    addChild(root);

    auto scroll = LFScrollView::createVertical();
    scroll->matchParentWidth();
    scroll->setFlexGrow(1.0f);
    scroll->setFlexShrink(1.0f);
    scroll->setFlexBasis(0.0f);
    scroll->setMinHeight(0.0f);
    scroll->setBackgroundColor(kBackground);
    scroll->setBounces(true);
    root->addChild(scroll);

    m_content = LFLinear::createVertical();
    m_content->setWidthPercent(100.0f);
    m_content->setMaxWidth(kContentMaxWidth);
    m_content->setAlignSelf(LFAlign::Center);
    m_content->wrapContentHeight();
    m_content->setPadding(LFLayoutEdge::Horizontal, 20.0f);
    m_content->setPadding(LFLayoutEdge::Top, 24.0f);
    m_content->setPadding(LFLayoutEdge::Bottom, 32.0f);
    scroll->addChild(m_content);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(40.0f);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    m_content->addChild(header);

    auto logo = LFBox::create();
    logo->setWidth(32.0f);
    logo->setHeight(32.0f);
    logo->setBackgroundColor(kBackground);
    logo->setBorder(1.0f, kBorder);
    logo->setBorderRadius(8.0f);
    logo->addChild(makeIcon("icon_leaf.png", 20.0f), LFBoxAlign::Center);
    header->addChild(logo);

    header->addChild(makeText(
            "Leaf",
            18.0f,
            kText,
            LFFontWeight::SemiBold));

    auto spacer = LFBox::create();
    spacer->setFlexGrow(1.0f);
    spacer->setMinWidth(1.0f);
    header->addChild(spacer);

    auto version = LFBox::create();
    version->setWidth(64.0f);
    version->setHeight(28.0f);
    version->setBackgroundColor(kSurface);
    version->setBorder(1.0f, kBorder);
    version->setBorderRadius(14.0f);
    version->addChild(
            makeText(
                    std::string("v") + LEAF_APPLICATION_VERSION,
                    12.0f,
                    kText,
                    LFFontWeight::Medium),
            LFBoxAlign::Center);
    header->addChild(version);

    m_title = makeText(
            "演示中心",
            28.0f,
            kText,
            LFFontWeight::SemiBold);
    m_title->matchParentWidth();
    m_title->wrapContentHeight();
    m_title->setMargin(LFLayoutEdge::Top, 18.0f);
    m_content->addChild(m_title);

    m_subtitle = makeText(
            "Leaf 跨平台框架核心能力演示。",
            14.0f,
            kTextMuted,
            LFFontWeight::Regular);
    m_subtitle->matchParentWidth();
    m_subtitle->wrapContentHeight();
    m_subtitle->setLineHeight(1.5f);
    m_subtitle->setMargin(LFLayoutEdge::Top, 4.0f);
    m_content->addChild(m_subtitle);

    m_entriesHost = LFLinear::createVertical();
    m_entriesHost->matchParentWidth();
    m_entriesHost->wrapContentHeight();
    m_entriesHost->setSpacing(12.0f);
    m_entriesHost->setMargin(LFLayoutEdge::Top, 20.0f);
    m_content->addChild(m_entriesHost);

    auto footer = LFLinear::createVertical();
    footer->matchParentWidth();
    footer->wrapContentHeight();
    footer->setBackgroundColor(kSurface);
    root->addChild(footer);

    auto divider = LFBox::create();
    divider->matchParentWidth();
    divider->setHeight(1.0f);
    divider->setBackgroundColor(kBorder);
    footer->addChild(divider);

    auto footerRow = LFLinear::createHorizontal();
    footerRow->setWidthPercent(100.0f);
    footerRow->setMaxWidth(kContentMaxWidth);
    footerRow->setAlignSelf(LFAlign::Center);
    footerRow->wrapContentHeight();
    footerRow->setGravity(LFAlignment::Start, LFAlignment::Center);
    footerRow->setSpacing(12.0f);
    footerRow->setPadding(LFLayoutEdge::Horizontal, 20.0f);
    footerRow->setPadding(LFLayoutEdge::Vertical, 14.0f);
    footer->addChild(footerRow);

    auto product = makeText(
            "Leaf Cross-Platform",
            11.5f,
            kTextMuted,
            LFFontWeight::Medium);
    product->setFlexGrow(1.0f);
    footerRow->addChild(product);

    m_footerCount = makeText(
            "0",
            11.5f,
            kTextMuted,
            LFFontWeight::Medium);
    footerRow->addChild(m_footerCount);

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
    m_subtitle->setText(LFI18n::get("examples.subtitle"));
    for (EntryView& entry : m_entries) {
        entry.label->setText(LFI18n::get(entry.labelKey));
        entry.description->setText(LFI18n::get(entry.descriptionKey));
    }
    if (m_footerCount) {
        m_footerCount->setText(
                std::to_string(m_entries.size()) + " " +
                LFI18n::get("examples.footer.modules"));
    }
}
