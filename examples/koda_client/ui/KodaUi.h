#ifndef KODA_CLIENT_UI_H
#define KODA_CLIENT_UI_H

#include "AgentTheme.h"
#include "LFEngine.h"

#include <cstdint>
#include <memory>
#include <string>

class LFButton;
class LFImage;
class LFText;

namespace koda_client::ui {

void clearChildren(const LFNode::Ptr& node);
std::string trimmed(const std::string& value);

std::shared_ptr<LFText> makeText(
        const std::string& value,
        float size = 14.0f,
        uint32_t color = theme::kText,
        LFFontWeight weight = LFFontWeight::Regular);
std::shared_ptr<LFText> makeBlockText(
        const std::string& value,
        float size = 14.0f,
        uint32_t color = theme::kText,
        LFFontWeight weight = LFFontWeight::Regular);
std::shared_ptr<LFButton> makeButton(
        const std::string& label,
        float height = 36.0f,
        uint32_t background = theme::kPanel,
        uint32_t textColor = theme::kText,
        float fontSize = 13.5f,
        float horizontalPadding = 14.0f);
std::shared_ptr<LFImage> makeIcon(
        const std::string& path,
        float size);
std::shared_ptr<LFButton> makeIconButton(
        const std::string& iconPath,
        float buttonSize = 36.0f,
        float iconSize = 19.0f,
        uint32_t background = theme::kPanel,
        uint32_t pressedBackground = theme::kHover,
        uint32_t borderColor = theme::kBorder,
        float borderRadius = 9.0f);

} // namespace koda_client::ui

#endif // KODA_CLIENT_UI_H
