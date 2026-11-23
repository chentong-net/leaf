#ifndef AGENT_CLIENT_THEME_H
#define AGENT_CLIENT_THEME_H

#include <cstdint>

namespace agent_client::theme {

inline constexpr uint32_t kBackground = 0xFFFFFFFF;
inline constexpr uint32_t kPanel = 0xFFFAFAFA;
inline constexpr uint32_t kHover = 0xFFF4F4F5;
inline constexpr uint32_t kCodeBackground = 0xFFF4F4F5;
inline constexpr uint32_t kBorder = 0xFFE4E4E7;
inline constexpr uint32_t kBorderStrong = 0xFFD4D4D8;
inline constexpr uint32_t kText = 0xFF09090B;
inline constexpr uint32_t kTextDim = 0xFF71717A;
inline constexpr uint32_t kTextFaint = 0xFFA1A1AA;
inline constexpr uint32_t kSuccess = 0xFF16A34A;
inline constexpr uint32_t kDanger = 0xFFDC2626;
inline constexpr uint32_t kWarning = 0xFFD97706;
inline constexpr uint32_t kAccentSoft = 0xFFF4F4F5;
inline constexpr float kSidebarWidth = 264.0f;
inline constexpr float kHeaderHeight = 52.0f;
inline constexpr float kContentPadding = 24.0f;

} // namespace agent_client::theme

#endif // AGENT_CLIENT_THEME_H
