//
// Created by Chen Tong on 2026/2/2.
//

#ifndef PROFILEPAGE_H
#define PROFILEPAGE_H

#include <cstdint>

#include "LFEngine.h"

class ProfilePage : public LFPage {
public:
    // 工厂方法
    static std::shared_ptr<ProfilePage> create();

    ProfilePage();
    virtual ~ProfilePage() = default;

    // 生命周期
    void onEnter() override;

private:
    void initializeLocalization();
    void initializePageLayout();
    void handleI18nReady(bool ready);
    void handleLanguageSelection(int index);
    void loadProfile(int languageIndex, bool allowFallback);
    void handleProfileLoaded(
            const std::shared_ptr<LFData>& loadedData,
            int languageIndex,
            bool allowFallback);
    void initUI();
    void clearContent();
    void showLoadError(const std::string& message);
    std::string localizedText(
            const std::string& key,
            const std::string& fallback) const;
    std::shared_ptr<LFText> createLabel(
            const std::string& text,
            float size,
            uint32_t color,
            bool bold = false) const;
    std::shared_ptr<LFNode> buildICP(const std::string& icpText) const;
    LFDropdown::Ptr createLanguageDropdown();

    // UI 构建辅助方法
    // 为了保持 initUI 整洁，将各板块的构建逻辑拆分

    // 个人信息
    std::shared_ptr<LFNode> createHeaderSection();

    // 统计栏
    std::shared_ptr<LFNode> createStatsBar();

    // 章节标题
    std::shared_ptr<LFNode> createSectionTitle(const std::string& title);

    // 教育背景
    std::shared_ptr<LFNode> createEducationCard(
            const std::string& university,
            const std::string& time,
            const std::string& dept,
            const std::string& degree,
            const std::string& logo
    );

    // 工作经历
    std::shared_ptr<LFNode> createWorkExperienceItem(
            const std::string& company,
            const std::string& role,
            const std::string& time,
            const std::string& logoSrc
    );

    // 项目经历
    std::shared_ptr<LFNode> createProjectCard(
            const std::string& title,
            const std::string& respLabel,
            const std::string& urlLabel,
            const std::string& tags,
            const std::string& info,
            const std::string& note,
            const std::vector<std::string> resp,
            std::string url
    );

    // 技能标签
    std::shared_ptr<LFNode> createSkillCloud();

    // 样式常量
    const float CARD_RADIUS = 12.0f;
    const float PAGE_PADDING = 20.0f;

    std::shared_ptr<LFJSONObject> data;
    LFScrollView::Ptr scrollView;
    std::shared_ptr<LFLinear> content;
    LFDropdown::Ptr languageDropdown;
    int activeLanguageIndex = 0;
    uint64_t profileRequestId = 0;
    float fontScale = 1.0f;
};

#endif // PROFILEPAGE_H
