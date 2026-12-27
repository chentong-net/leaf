#ifndef KODA_SETTINGS_UI_H
#define KODA_SETTINGS_UI_H

#include "AgentTheme.h"
#include "LFEngine.h"
#include "view/layout/LFGrid.h"
#include "view/wrapped/LFButton.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class LFInput;
class LFLinear;
class LFOverlay;
class LFScrollView;
class LFText;
class LFTextArea;

namespace koda_client::settings_ui {

inline constexpr uint32_t kModalBarrier = 0x7309090B;
inline constexpr uint32_t kDangerBorder = 0xFFF0CFCF;

std::shared_ptr<LFButton> makeSettingsButton(
        const std::string& label,
        float height = 36.0f,
        uint32_t background = theme::kPanel,
        uint32_t textColor = theme::kText);
std::shared_ptr<LFText> makeCenteredText(
        const std::string& value,
        float fontSize,
        uint32_t color,
        LFFontWeight weight = LFFontWeight::Regular,
        float height = 20.0f);
std::shared_ptr<LFLinear> makePillLabel(
        const std::string& value,
        float height = 20.0f,
        uint32_t background = theme::kHover,
        uint32_t textColor = theme::kText,
        float fontSize = 10.5f);
std::shared_ptr<LFLinear> makeChoiceRow(
        const std::vector<std::pair<std::string, std::string>>& options,
        const std::string& selectedValue,
        const std::function<void(const std::string&)>& onSelected);
std::shared_ptr<LFInput> makeInput(
        const std::string& value,
        const std::string& placeholder,
        bool password = false);
std::shared_ptr<LFTextArea> makeTextArea(
        const std::string& value,
        const std::string& placeholder,
        float height = 88.0f);
std::shared_ptr<LFLinear> makeField(
        const std::string& label,
        const LFNode::Ptr& control,
        const std::string& hint = {});
void addDivider(const std::shared_ptr<LFLinear>& parent);
std::shared_ptr<LFLinear> addSection(
        const std::shared_ptr<LFLinear>& parent,
        const std::string& title,
        const std::string& subtitle = {});
std::shared_ptr<LFGrid> makeGrid(bool mobile);
std::pair<float, float> dialogSize(bool mobile, float desktopWidth);
std::shared_ptr<LFLinear> makeDialogPanel(
        bool mobile,
        float desktopWidth);
std::shared_ptr<LFLinear> addDialogHeader(
        const std::shared_ptr<LFLinear>& panel,
        const std::string& title,
        const std::string& subtitle,
        const std::shared_ptr<LFOverlay>& overlay,
        const std::vector<LFNode::Ptr>& actions = {},
        bool mobile = false,
        std::function<void()> onBack = nullptr);
void addFeedbackBar(
        const std::shared_ptr<LFLinear>& panel,
        const std::shared_ptr<LFText>& feedback);
void addActionBar(
        const std::shared_ptr<LFLinear>& panel,
        const std::vector<LFNode::Ptr>& actions);
std::shared_ptr<LFScrollView> addDialogBody(
        const std::shared_ptr<LFLinear>& panel,
        std::shared_ptr<LFLinear>& content);
std::shared_ptr<LFLinear> makeReadonlyBlock(const std::string& value);

} // namespace koda_client::settings_ui

#endif // KODA_SETTINGS_UI_H
