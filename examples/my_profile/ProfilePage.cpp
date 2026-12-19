//
// Created by Chen Tong on 2026/2/2.
//

#include "ProfilePage.h"
#include "ProfileSecurity.h"
#include "LFI18n.h"
#include "plugin/LFPlugin.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten/em_js.h>
#endif

namespace {

struct ProfileLanguageConfig {
    const char* localeTag;
    const char* assetName;
    const char* displayName;
    float fontScale;
};

constexpr ProfileLanguageConfig kProfileLanguages[] = {
        {"zh-CN", "profile-zh", "中文", 1.0f},
        {"en-US", "profile-en", "English", 0.9f},
        {"ru-RU", "profile-ru", "Русский", 0.9f},
};

constexpr int kProfileLanguageCount =
        static_cast<int>(sizeof(kProfileLanguages) / sizeof(kProfileLanguages[0]));

int languageIndexForLocale(const LFLocale& locale) {
    if (locale.languageCode == "en") return 1;
    if (locale.languageCode == "ru") return 2;
    return 0;
}

#if defined(__EMSCRIPTEN__)

EM_JS(int, readStoredProfileLanguage, (char* output, int outputSize), {
    try {
        const value = window.localStorage.getItem("leaf.myProfile.language");
        if (!value || outputSize <= 0) return 0;
        const length = lengthBytesUTF8(value);
        if (length + 1 > outputSize) return 0;
        stringToUTF8(value, output, outputSize);
        return length;
    } catch (error) {
        return 0;
    }
});

EM_JS(void, storeProfileLanguage, (const char* languageTag), {
    try {
        const value = UTF8ToString(languageTag);
        if (value) window.localStorage.setItem("leaf.myProfile.language", value);
    } catch (error) {
    }
});

#endif

} // namespace

// 颜色配置
static const uint32_t COL_BG          = 0xFFF5F7FA; // 页面背景
static const uint32_t COL_CARD_BG     = 0xFFFFFFFF; // 卡片背景
static const uint32_t COL_PRIMARY     = 0xFF0052D9; // 科技蓝
static const uint32_t COL_TEXT_MAIN   = 0xFF1D1D1F; // 主要文字
static const uint32_t COL_TEXT_SUB    = 0xFF6E6E73; // 次要文字
static const uint32_t COL_DIVIDER     = 0xFFE5E5E5; // 分割线
static const uint32_t COL_SHADOW      = 0x1A000000; // 阴影颜色 (10%透明度)

// 字体大小
static const float FS_TITLE  = 22.0f;
static const float FS_HEAD   = 18.0f;
static const float FS_BODY   = 15.0f;
static const float FS_SMALL  = 13.0f;

std::shared_ptr<ProfilePage> ProfilePage::create() {
    auto page = std::make_shared<ProfilePage>();
    page->initializeLocalization();
    return page;
}

void ProfilePage::initializeLocalization() {
    std::weak_ptr<ProfilePage> weakSelf =
            std::static_pointer_cast<ProfilePage>(shared_from_this());
    LFI18n::initialize([weakSelf](bool ready) {
        if (auto self = weakSelf.lock()) {
            self->handleI18nReady(ready);
        }
    });
}

void ProfilePage::initializePageLayout() {
    if (scrollView) return;

    setBackgroundColor(COL_BG);
    scrollView = LFScrollView::createVertical();
    scrollView->matchParentWidth();
    scrollView->matchParentHeight();
    scrollView->setScrollBarEnabled(false);
    scrollView->setBounces(false);
    addChild(scrollView);

    content = LFLinear::createVertical();
    content->matchParentWidth();
    content->wrapContentHeight();
    content->setPadding(LFLayoutEdge::All, PAGE_PADDING);
    content->setPadding(LFLayoutEdge::Bottom, 20.0f);
    scrollView->addChild(content);
}

void ProfilePage::handleI18nReady(bool ready) {
    int languageIndex = 0;
    if (ready) {
        languageIndex = languageIndexForLocale(LFI18n::getCurrentLanguage());
#if defined(__EMSCRIPTEN__)
        char storedLanguage[32] = {};
        const int storedLength = readStoredProfileLanguage(
                storedLanguage,
                static_cast<int>(sizeof(storedLanguage))
        );
        if (storedLength > 0) {
            const std::string languageTag(storedLanguage, storedLanguage + storedLength);
            if (LFI18n::setLanguage(languageTag)) {
                languageIndex = languageIndexForLocale(LFLocale::fromTag(languageTag));
            }
        }
#endif
    }

    activeLanguageIndex = languageIndex;
    fontScale = kProfileLanguages[languageIndex].fontScale;
    initializePageLayout();
    loadProfile(languageIndex, true);
}

void ProfilePage::handleLanguageSelection(int index) {
    if (index < 0 || index >= kProfileLanguageCount) return;
    if (index == activeLanguageIndex) return;

    if (!LFI18n::setLanguage(kProfileLanguages[index].localeTag)) {
        languageDropdown->setSelectedIndex(activeLanguageIndex, false);
        return;
    }

#if defined(__EMSCRIPTEN__)
    storeProfileLanguage(kProfileLanguages[index].localeTag);
#endif

    activeLanguageIndex = index;
    fontScale = kProfileLanguages[index].fontScale;
    loadProfile(index, true);
}

void ProfilePage::loadProfile(int languageIndex, bool allowFallback) {
    if (languageIndex < 0 || languageIndex >= kProfileLanguageCount) return;

    const uint64_t requestId = ++profileRequestId;
    const std::string assetName = kProfileLanguages[languageIndex].assetName;
    std::weak_ptr<ProfilePage> weakSelf =
            std::static_pointer_cast<ProfilePage>(shared_from_this());
    LFResourceProvider::getInstance().fetchAsset(
            assetName,
            [weakSelf, requestId, languageIndex, allowFallback](
                    std::shared_ptr<LFData> loadedData) {
                LFPluginCenter::dispatchToMain([
                        weakSelf,
                        requestId,
                        languageIndex,
                        allowFallback,
                        loadedData = std::move(loadedData)]() {
                    if (auto self = weakSelf.lock()) {
                        if (requestId != self->profileRequestId) return;
                        self->handleProfileLoaded(loadedData, languageIndex, allowFallback);
                    }
                });
            }
    );
}

void ProfilePage::handleProfileLoaded(
        const std::shared_ptr<LFData>& loadedData,
        int languageIndex,
        bool allowFallback) {
    if (!loadedData || !loadedData->data || loadedData->size < 4 ||
        (loadedData->size - 4) % 8 != 0) {
        if (languageIndex != 0 && allowFallback) {
            loadProfile(0, false);
            return;
        }
        data.reset();
        showLoadError(localizedText(
                "profile.error.asset_unavailable",
                "个人资料暂时无法加载。"
        ));
        return;
    }

    try {
        std::vector<unsigned char> rawData(
                loadedData->data,
                loadedData->data + loadedData->size
        );
        const std::string jsonCode = ProfileSecurity::decrypt_profile_data(rawData);
        if (jsonCode.empty()) {
            data.reset();
            showLoadError(localizedText(
                    "profile.error.decrypt_failed",
                    "个人资料无法解密。"
            ));
            return;
        }

        auto parsedData = LFJSONParser::parse(jsonCode);
        if (!parsedData) {
            data.reset();
            showLoadError(localizedText(
                    "profile.error.parse_failed",
                    "个人资料格式无效，无法解析。"
            ));
            return;
        }

        data = std::move(parsedData);
        initUI();
    } catch (...) {
        data.reset();
        showLoadError(localizedText(
                "profile.error.parse_failed",
                "个人资料格式无效，无法解析。"
        ));
    }
}

std::string ProfilePage::localizedText(
        const std::string& key,
        const std::string& fallback) const {
    if (!LFI18n::isReady()) return fallback;
    const std::string value = LFI18n::get(key);
    return value == key ? fallback : value;
}

std::shared_ptr<LFText> ProfilePage::createLabel(
        const std::string& text,
        float size,
        uint32_t color,
        bool bold) const {
    auto label = std::make_shared<LFText>();
    label->setText(text);
    label->setFontSize(size * fontScale);
    label->setTextColor(color);
    label->setTextHAlign(LFTextHAlign::Center);
    label->setTextVAlign(LFTextVAlign::Center);
    if (bold) {
        label->setFontWeight(LFFontWeight::Bold);
    }
    return label;
}

ProfilePage::ProfilePage() {
    // 构造函数
}

void ProfilePage::onEnter() {
    LFPage::onEnter();
    // 可以在这里做埋点统计
}

void ProfilePage::clearContent() {
    if (!content) return;

    auto children = content->getChildren();
    for (const auto& child : children) {
        if (child) {
            content->removeChild(child);
        }
    }
}

void ProfilePage::showLoadError(const std::string& message) {
    initializePageLayout();
    clearContent();
    scrollView->scrollTo(0, false);
    auto text = createLabel(message, FS_BODY, COL_TEXT_SUB);
    text->matchParentWidth();
    text->wrapContentHeight();
    text->setPadding(LFLayoutEdge::All, PAGE_PADDING);
    content->addChild(text);
}

void ProfilePage::initUI() {
    initializePageLayout();
    clearContent();
    scrollView->scrollTo(0, false);

    // ==========================================
    // 组装各板块
    // ==========================================

    // A. 头部信息
    content->addChild(createHeaderSection());

    // B. 核心指标栏
    content->addChild(createStatsBar());

    // C. 专业技能
    content->addChild(createSectionTitle(data->at("skill").at("title").asString()));
    content->addChild(createSkillCloud());

    // D. 工作经历
    content->addChild(createSectionTitle(data->at("work").at("title").asString()));
    // 这种容器用于绘制左侧的时间轴线
    auto workContainer = LFLinear::createVertical();
    workContainer->matchParentWidth();
    auto workList = data->at("work").at("list").asArray();
    for (auto item : workList) {
        workContainer->addChild(createWorkExperienceItem(
        item.at("company").asString(),
        item.at("role").asString(),
        item.at("time").asString(),
        item.at("logoSrc").asString()
        ));
    }
    content->addChild(workContainer);

    // E. 教育背景
    content->addChild(createSectionTitle(data->at("edu").at("title").asString()));
    auto eduContainer = LFLinear::createVertical();
    eduContainer->matchParentWidth();
    eduContainer->setSpacing(16);
    auto eduList = data->at("edu").at("list").asArray();
    for (int i = 0; i < eduList.size(); i++) {
        auto item = eduList[i];
        eduContainer->addChild(createEducationCard(
            item.at("school").asString(),
            item.at("time").asString(),
            item.at("department").asString(),
            item.at("degree").asString(),
            item.at("logoSrc").asString()
        ));
    }
    eduContainer->setMargin(LFLayoutEdge::Bottom, 16);
    content->addChild(eduContainer);

    // F. 项目经历
    content->addChild(createSectionTitle(data->at("project").at("title").asString()));
    auto projectList = data->at("project").at("list").asArray();
    for (auto item : projectList) {
        auto respList = item.at("resp").asArray();
        auto tl = std::vector<std::string>();
        if (!respList.empty()) {
            for (auto t : respList) {
                tl.push_back(t.asString());
            }
        }
        content->addChild(createProjectCard(
            item.at("title").asString(),
            data->at("project").at("resp-title").asString(),
            data->at("project").at("url-title").asString(),
            item.at("tags").asString(),
            item.at("info").asString(),
            item.at("note").asString(),
            tl,
            item.at("url").asString()
        ));
    }

    // ICP 备案信息
    auto icpText = data->at("icp");
    if (!icpText.asString().empty()) {
        content->addChild(buildICP(icpText.asString()));
    }

}

// ==========================================
// 组件实现细节
// ==========================================

LFDropdown::Ptr ProfilePage::createLanguageDropdown() {
    std::vector<std::string> languageNames;
    for (int i = 0; i < kProfileLanguageCount; ++i) {
        languageNames.emplace_back(kProfileLanguages[i].displayName);
    }

    auto dropdown = LFDropdown::create(languageNames);
    dropdown->setDisplayMode(LFDropdownDisplayMode::Popup);
    dropdown->setIndicatorText("", "");
    dropdown->setWidth(64);
    dropdown->setOptionHeight(32);
    dropdown->setMaxPanelHeight(96);
    dropdown->setFontSize(12);
    dropdown->setTextColor(COL_TEXT_SUB);
    dropdown->setSelectedTextColor(COL_PRIMARY);
    dropdown->setTriggerBackgroundColor(0xFFFFFFFF, 0xFFEAF2FF);
    dropdown->setPanelBackgroundColor(COL_CARD_BG);
    dropdown->setOptionBackgroundColor(COL_CARD_BG, 0xFFF3F7FC, 0xFFE8F2FF);
    dropdown->setBorderColor(0xFFC5D0E0);
    dropdown->setCornerRadius(14);
    if (auto panel = dropdown->getPanelContainer()) {
        panel->setBorderRadius(8);
    }

    auto trigger = dropdown->getTriggerButton();
    if (trigger) {
        trigger->setHeight(28);
        trigger->setPadding(LFLayoutEdge::All, 0);
    }

    dropdown->setPositionType(LFPositionType::Absolute);
    dropdown->setPosition(LFLayoutEdge::Top, 0);
    dropdown->setPosition(LFLayoutEdge::Right, 0);
    dropdown->setSelectedIndex(activeLanguageIndex, false);

    std::weak_ptr<ProfilePage> weakSelf =
            std::static_pointer_cast<ProfilePage>(shared_from_this());
    dropdown->setOnSelectionChanged([weakSelf](int index, const std::string&) {
        if (auto self = weakSelf.lock()) {
            self->handleLanguageSelection(index);
        }
    });
    return dropdown;
}

std::shared_ptr<LFNode> ProfilePage::createHeaderSection() {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->setHeight(200);
    card->setMargin(LFLayoutEdge::Bottom, 16);
    card->setGravity(LFAlignment::Center, LFAlignment::Center);

    auto column = LFLinear::createVertical();
    column->setSpacing(10);
    column->matchParentWidth();
    column->matchParentHeight();
    column->setAlignItems(LFAlign::Center); // 垂直居中
    column->setGravity(LFAlignment::Center, LFAlignment::Center);

    // 头像
    auto avatar = std::make_shared<LFImage>();
    avatar->setSrc(data->at("avatar").asString());
    avatar->setWidth(80);
    avatar->setHeight(80);
    avatar->setBorderRadius(40); // 圆形
    avatar->setBackgroundColor(0xFFE0E0E0); // 占位色
    avatar->setBorder(2.0f, 0xFFFFFFFF); // 白圈描边，增加精致感
    avatar->setShadow(0, 2, 8, 0, 0x33000000);
    column->addChild(avatar);

    auto name = createLabel(data->at("name").asString(), 26, COL_TEXT_MAIN, true);
    name->setTextHAlign(LFTextHAlign::Center);
    name->setMargin(LFLayoutEdge::Top, 20);
    column->addChild(name);

    auto role = createLabel(data->at("role").asString(), 15, COL_TEXT_SUB);
    role->setTextHAlign(LFTextHAlign::Center);
    role->setMargin(LFLayoutEdge::Top, 5);
    column->addChild(role);

    auto contact = std::make_shared<LFText>();
    contact->wrapContentHeight();
    contact->setTextHAlign(LFTextHAlign::Center);
    contact->setTextVAlign(LFTextVAlign::Center);
    contact->setText(data->at("email").asString());
    contact->setTextColor(COL_PRIMARY);
    contact->setFontSize(11 * fontScale);

    column->addChild(contact);
    card->addChild(column);

    languageDropdown = createLanguageDropdown();
    card->addChild(languageDropdown);

    return card;
}

std::shared_ptr<LFNode> ProfilePage::createStatsBar() {
    auto container = LFLinear::createVertical();
    container->matchParentWidth();
    container->setDistribution(LFDistribution::Pack);
    container->setPadding(LFLayoutEdge::Vertical, 10);
    container->setMargin(LFLayoutEdge::Bottom, 10);

    auto valuesRow = LFLinear::createHorizontal();
    valuesRow->matchParentWidth();
    valuesRow->setAlignItems(LFAlign::Stretch);

    auto labelsRow = LFLinear::createHorizontal();
    labelsRow->matchParentWidth();
    labelsRow->setAlignItems(LFAlign::Stretch);
    labelsRow->setMargin(LFLayoutEdge::Top, 4);

    auto statList = data->at("stats").asArray();
    for (auto stat : statList) {
        auto v = createLabel(stat.at("value").asString(), 18, COL_TEXT_MAIN, true);
        v->setWidthPercent(25.0f);
        valuesRow->addChild(v);

        auto l = createLabel(stat.at("label").asString(), 12, COL_TEXT_SUB);
        l->setWidthPercent(25.0f);
        labelsRow->addChild(l);
    }

    container->addChild(valuesRow);
    container->addChild(labelsRow);
    return container;
}

std::shared_ptr<LFNode> ProfilePage::createSectionTitle(const std::string& title) {
    auto text = createLabel(title, FS_HEAD, COL_TEXT_MAIN, true);
    text->setTextHAlign(LFTextHAlign::Left);
    // 左侧加一个小竖条装饰，增加设计感
    auto wrapper = LFLinear::createHorizontal();
    wrapper->setGravity(LFAlignment::Start, LFAlignment::Center);
    wrapper->setMargin(LFLayoutEdge::Top, 15);
    wrapper->setMargin(LFLayoutEdge::Bottom, 12);

    auto bar = LFBox::create();
    bar->setWidth(4);
    bar->setHeight(16);
    bar->setBackgroundColor(COL_PRIMARY);
    bar->setBorderRadius(2);
    bar->setMargin(LFLayoutEdge::Right, 8);

    wrapper->addChild(bar);
    wrapper->addChild(text);
    return wrapper;
}

std::shared_ptr<LFNode> ProfilePage::createSkillCloud() {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    // card->setBackgroundColor(0x80FFFFFF);
    // card->setBorderRadius(CARD_RADIUS);
    // card->setShadow(0, 2, 8, 0, 0x0D000000); // 极淡阴影
    card->setPadding(LFLayoutEdge::Horizontal, 16);
    card->setPadding(LFLayoutEdge::Bottom, 16);

    auto flow = LFLinear::createHorizontal();
    flow->matchParentWidth();
    flow->wrapContentHeight();
    flow->setSpacing(10);
    flow->setGravity(LFAlignment::Start, LFAlignment::Center);
    flow->setFlexWrap(LFWrap::Wrap); // 关键：自动换行

    struct Skill {
        std::string name;
        uint32_t bgColor;
        uint32_t pressedColor;
        uint32_t textColor;
    };

    std::vector<Skill> skills = {
            {"Android", 0xFFE8F5E9, 0xFFC8E6C9, 0xFF2E7D32},
            {"iOS", 0xFFF5F5F5, 0xFFEEEEEE, 0xFF424242},
            {"Flutter", 0xFFE1F5FE, 0xFFB3E5FC, 0xFF0277BD},
            {"OpenGL", 0xFFF3E5F5, 0xFFE1BEE7, 0xFF7B1FA2},
            {"FFmpeg", 0xFFF1F8E9, 0xFFDCEDC8, 0xFF33691E},
            {"Server", 0xFFE8EAF6, 0xFFC5CAE9, 0xFF3F51B5},
            {"Golang", 0xFFE0F7FA, 0xFFB2EBF2, 0xFF00838F},
    };

    for (const auto& skill : skills) {
        auto btn = LFButton::create();
        btn->setWidth(60);
        btn->setHeight(30);
        btn->setBackgroundColor(LFButtonState::Normal, skill.bgColor);
        btn->setBackgroundColor(LFButtonState::Pressed, skill.pressedColor);
        btn->setBorderRadius(15);
        btn->setText(skill.name);
        btn->setFontSize(11 * fontScale);
        btn->setTextColor(skill.textColor);
        btn->setOnTap([skill](const LFPoint& location) {
            LF_LOGI("%s", skill.name.c_str());
        });
        flow->addChild(btn);
    }
    card->addChild(flow);
    return card;
}

std::shared_ptr<LFNode> ProfilePage::createWorkExperienceItem(
        const std::string& company,
        const std::string& role,
        const std::string& time,
        const std::string& logoSrc
)
{

    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->wrapContentHeight();
    row->setMinHeight(80);
    row->setSpacing(10);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setPadding(LFLayoutEdge::Horizontal, 16);
    row->setBackgroundColor(COL_CARD_BG);
    row->setBorderRadius(CARD_RADIUS);
    row->setShadow(0, 4, 12, 0, COL_SHADOW);

    auto logo = std::make_shared<LFImage>();
    logo->setFit(LFImageFit::Fill);
    logo->setSrc(logoSrc);
    logo->setWidth(50);
    logo->setHeight(50);
    logo->setBorderRadius(CARD_RADIUS);
    logo->setBorder(1, 0xFFD1E1FA);
    row->addChild(logo);

    auto content = LFLinear::createVertical();
    content->setFlexGrow(1.0f);
    content->setFlexShrink(1.0f);

    auto compText = createLabel(company, 14, COL_TEXT_MAIN, true);
    compText->setTextColor(0xFF000000);
    compText->setTextHAlign(LFTextHAlign::Left);
    content->addChild(compText);

    auto roleRow = LFLinear::createHorizontal();
    roleRow->setDistribution(LFDistribution::Pack);
    roleRow->setAlignItems(LFAlign::Center);
    roleRow->matchParentWidth();
    roleRow->setMargin(LFLayoutEdge::Top, 12);

    auto roleText = createLabel(role, 12, COL_TEXT_SUB);
    roleText->setTextHAlign(LFTextHAlign::Left);
    roleText->setTextColor(0xFF444444);
    roleText->setFlexGrow(1.0f);
    roleText->setFlexShrink(1.0f);
    auto timeText = createLabel(time, 12, 0xFF999999);
    timeText->setTextHAlign(LFTextHAlign::Right);
    timeText->setTextColor(0xFF444444);
    timeText->setMargin(LFLayoutEdge::Left, 12);
    roleRow->addChild(roleText);
    roleRow->addChild(timeText);
    content->addChild(roleRow);

    row->setPadding(LFLayoutEdge::Vertical, 16);
    row->setMargin(LFLayoutEdge::Bottom, 16);

    row->addChild(content);
    return row;
}

std::shared_ptr<LFNode> ProfilePage::createEducationCard(
        const std::string& universityText,
        const std::string& timeText,
        const std::string& deptText,
        const std::string& degreeText,
        const std::string& logoSrc
) {
    auto card = LFLinear::createHorizontal();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setDistribution(LFDistribution::Pack);

    auto row = LFLinear::createHorizontal();
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setFlexGrow(1.0f);
    row->setFlexShrink(1.0f);
    row->wrapContentHeight();
    row->setBackgroundColor(COL_CARD_BG);
    row->setBorderRadius(CARD_RADIUS);
    row->setPadding(LFLayoutEdge::All, 16);
    row->setShadow(0, 4, 12, 0, COL_SHADOW);

    auto logo = std::make_shared<LFImage>();
    logo->setWidth(50);
    logo->setHeight(50);
    logo->setBorderRadius(25);
    logo->setSrc(logoSrc);
    logo->setFit(LFImageFit::Fill);
    row->addChild(logo);

    auto info = LFLinear::createVertical();
    info->setMargin(LFLayoutEdge::Left, 12);
    info->setFlexGrow(1.0f);
    info->setFlexShrink(1.0f);

    auto universityRow = LFLinear::createHorizontal();
    universityRow->setDistribution(LFDistribution::Pack);
    universityRow->setAlignItems(LFAlign::Center);
    universityRow->setFlexGrow(1.0f);
    universityRow->setFlexShrink(1.0f);

    auto university = createLabel(universityText, 16, COL_TEXT_MAIN, true);
    university->setTextHAlign(LFTextHAlign::Left);
    university->setTextVAlign(LFTextVAlign::Center);
    university->setFlexGrow(1.0f);
    university->setFlexShrink(1.0f);
    universityRow->addChild(university);

    auto time = createLabel(timeText, 14, 0xFF999999);
    time->setTextHAlign(LFTextHAlign::Right);
    time->setTextVAlign(LFTextVAlign::Center);
    time->setMargin(LFLayoutEdge::Left, 12);
    universityRow->addChild(time);

    info->addChild(universityRow);

    auto degreeRow = LFLinear::createHorizontal();
    degreeRow->setMargin(LFLayoutEdge::Top, 12);
    degreeRow->setDistribution(LFDistribution::Pack);
    degreeRow->setAlignItems(LFAlign::Center);
    degreeRow->setFlexGrow(1.0f);
    degreeRow->setFlexShrink(1.0f);

    auto dept = createLabel(deptText, 14, COL_TEXT_SUB);
    dept->setTextHAlign(LFTextHAlign::Left);
    dept->setTextVAlign(LFTextVAlign::Center);
    dept->setFlexGrow(1.0f);
    dept->setFlexShrink(1.0f);
    degreeRow->addChild(dept);

    auto degree = createLabel(degreeText, 14, COL_TEXT_SUB);
    degree->setTextHAlign(LFTextHAlign::Right);
    degree->setTextVAlign(LFTextVAlign::Center);
    degree->setMargin(LFLayoutEdge::Left, 12);
    degreeRow->addChild(degree);

    info->addChild(degreeRow);

    row->addChild(info);

    card->addChild(row);
    return card;
}

std::shared_ptr<LFNode> ProfilePage::createProjectCard(
        const std::string& title,
        const std::string& respLabel,
        const std::string& urlLabel,
        const std::string& tags,
        const std::string& info,
        const std::string& noteText,
        const std::vector<std::string> resp,
        std::string url)
{

    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setBackgroundColor(COL_CARD_BG);
    card->setBorderRadius(CARD_RADIUS);
    card->setShadow(0, 3, 10, 0, 0x14000000); // 稍微深一点的阴影体现层级
    card->setPadding(LFLayoutEdge::All, 16);
    card->setMargin(LFLayoutEdge::Bottom, 15);

    // 内部布局
    auto layout = LFLinear::createVertical();
    layout->matchParentWidth();

    auto topRow = LFLinear::createHorizontal();
    topRow->setGravity(LFAlignment::Center, LFAlignment::Center);
    topRow->setDistribution(LFDistribution::SpaceBetween);
    topRow->matchParentWidth();

    auto t = createLabel(title, 17, COL_TEXT_MAIN, true);
    t->setTextHAlign(LFTextHAlign::Left);
    topRow->addChild(t);

    auto add = std::make_shared<LFImage>();
    add->setSrc("arrow-right.png");
    add->setWidth(16);
    add->setHeight(16);
    add->setFit(LFImageFit::Fill);
    add->setVisible(false);
    topRow->addChild(add);

    layout->addChild(topRow);

    auto tagTxt = createLabel(tags, 12, COL_PRIMARY);
    tagTxt->setTextHAlign(LFTextHAlign::Left);
    tagTxt->setMargin(LFLayoutEdge::Top, 12);
    layout->addChild(tagTxt);

    auto sumTxt = createLabel(info, 14, 0xFF555555);
    sumTxt->setTextHAlign(LFTextHAlign::Left);
    sumTxt->setLineHeight(1.4f);
    sumTxt->setMargin(LFLayoutEdge::Top, 10);
    layout->addChild(sumTxt);

    if (!noteText.empty()) {
        auto note = createLabel(noteText, 13, 0xFF555555);
        note->setTextHAlign(LFTextHAlign::Left);
        note->setTextColor(0xFFFF0000);
        note->setMargin(LFLayoutEdge::Top, 16);
        layout->addChild(note);
    }

    card->addChild(layout);

    // 主要职责
    if (!resp.empty() || !url.empty()) {
        add->setVisible(true);
        // 展开容器
        auto respBox = LFLinear::createVertical();
        respBox->matchParentWidth();
        respBox->wrapContentHeight();
        respBox->setGravity(LFAlignment::Start, LFAlignment::Start);
        respBox->setMasksToBounds(true);         // 关键：裁剪内容，实现高度动画
        respBox->setHeight(0);                   // 初始高度为 0 (折叠状态)
        respBox->setOpacity(0);                  // 初始透明度 0

        auto divide = std::make_shared<LFNode>();
        divide->matchParentWidth();
        divide->setHeight(16);
        divide->setBackgroundColor(0x00000000);
        respBox->addChild(divide);

        // 内容填充
        auto respContent = LFLinear::createVertical();
        respContent->setGravity(LFAlignment::Start, LFAlignment::Start);
        respContent->setBorderRadius(CARD_RADIUS);
        respContent->setBackgroundColor(0xFFF7F8FA); // 浅灰背景，与白卡区分
        respContent->matchParentWidth();
        respContent->wrapContentHeight();
        respContent->setPadding(LFLayoutEdge::All, 16); // 内部留白

        if (!resp.empty()) {
            // 职责标题
            auto rTitle = createLabel(respLabel, 13, COL_TEXT_MAIN, true);
            rTitle->setTextHAlign(LFTextHAlign::Left);
            rTitle->setMargin(LFLayoutEdge::Bottom, 10);
            respContent->addChild(rTitle);

            // 职责列表
            for (const auto& itemStr : resp) {
                auto row = LFLinear::createHorizontal();
                row->matchParentWidth();
                row->setMargin(LFLayoutEdge::Bottom, 6);
                row->setGravity(LFAlignment::Start, LFAlignment::Baseline);

                // 圆点
                auto dot = createLabel("•", 14, COL_PRIMARY);
                dot->setMargin(LFLayoutEdge::Right, 8);

                // 文字
                auto text = createLabel(itemStr, 13, 0xFF666666);
                text->setTextHAlign(LFTextHAlign::Left);
                text->setTextVAlign(LFTextVAlign::Center);
                text->setLineHeight(1.4f);
                text->setFlexGrow(1.0f);
                text->setFlexShrink(1); // 允许换行

                row->addChild(dot);
                row->addChild(text);
                respContent->addChild(row);
            }
        }

        if (!url.empty()) {
            auto urlRow = LFLinear::createHorizontal();
            urlRow->matchParentWidth();
            urlRow->wrapContentHeight();
            // 如果上面有列表，给个顶部间距；如果只是链接，就不需要间距
            float topMargin = resp.empty() ? 0.0f : 10.0f;
            urlRow->setMargin(LFLayoutEdge::Top, topMargin);
            urlRow->setAlignItems(LFAlign::FlexStart);

            // 标签
            auto label = createLabel(urlLabel, 13, COL_TEXT_MAIN);
            label->setTextHAlign(LFTextHAlign::Left);

            // 链接
            auto link = createLabel(url, 13, COL_PRIMARY); // 品牌蓝
            link->setTextHAlign(LFTextHAlign::Left);
            link->matchParentWidth();
            link->setFlexGrow(1.0f);
            link->setFlexShrink(1); // URL太长允许换行

            urlRow->addChild(label);
            urlRow->addChild(link);
            respContent->addChild(urlRow);
        }

        respBox->addChild(respContent);
        card->addChild(respBox);

        // 展开/收起
        // 使用 shared_ptr 捕获状态，使得状态能跟随卡片生命周期
        auto isExpanded = std::make_shared<bool>(false);
        std::weak_ptr<LFLinear> weakResp = respBox;
        std::weak_ptr<LFImage> weakAdd = add;

        card->setOnTap([card, weakAdd, weakResp, isExpanded](const LFPoint& p) {
            auto box = weakResp.lock();
            if (!box) return;

            // 切换状态
            bool expanding = !(*isExpanded);
            *isExpanded = expanding;

            // 确定动画起止点
            float startH = box->getLayoutHeight();
            float endH = 0.0f;

            if (*isExpanded) {
                box->wrapContentHeight();
                float availableWidth = card->getLayoutWidth();
                // 减去左右 Padding 的大小
                box->calculateLayout(availableWidth - 32, NAN);
                box->setHeight(startH);
                endH = box->getLayoutHeight();
            }

            // 创建高度动画
            auto anim = LFValueAnimator<float>::of(startH, endH);
            anim->setDuration(0.3f); // 300ms
            anim->setEasing(LFEasingType::QuadOut); // 舒缓的减速曲线

            float startR, endR;
            if (*isExpanded) {
                startR = 0;
                endR = 90;
            } else {
                startR = 90;
                endR = 0;
            }
            auto addAnim = LFValueAnimator<float>::of(startR, endR);
            addAnim->setDuration(0.3f); // 300ms
            addAnim->setEasing(LFEasingType::QuadOut); // 舒缓的减速曲线

            // 更新回调
            anim->addUpdateListener([weakResp, expanding](const float& h) {
                if (auto b = weakResp.lock()) {
                    b->setHeight(h);
                    // 顺便做一个透明度渐变，体验更丝滑
                    // 展开时：透明度随高度增加；收起时：随高度减小
                    // 简单映射：高度 > 10px 开始显示
                    float alpha = std::min(1.0f, h / 50.0f);
                    b->setOpacity(alpha);
                }
            });

            addAnim->addUpdateListener([weakAdd, expanding](const float& r) {
                if (auto i = weakAdd.lock()) {
                    i->setRotate(r);
                }
            });

            anim->setOnEnd([weakResp, expanding]() {
                if (expanding) {
                    if (auto b = weakResp.lock()) {
                        b->wrapContentHeight(); // 设回 Auto
                    }
                }
            });

            anim->start();
            addAnim->start();
            // 注册到全局管理器以保持动画存活
            LFGlobalAnimationManager::getInstance().addAnimator(anim);
            LFGlobalAnimationManager::getInstance().addAnimator(addAnim);
        });
    }

    return card;
}

std::shared_ptr<LFNode> ProfilePage::buildICP(const std::string& icpText) const {
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->wrapContentHeight();
    row->setMargin(LFLayoutEdge::Top, 20);
    row->setGravity(LFAlignment::Center, LFAlignment::Center);
    auto icp = createLabel(icpText, 14, 0xFF999999);
    icp->setTextHAlign(LFTextHAlign::Center);
    icp->setTextVAlign(LFTextVAlign::Center);
    row->addChild(icp);
    return row;
}
