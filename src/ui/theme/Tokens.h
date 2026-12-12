#pragma once

#include <imgui.h>

namespace terra::ui::tokens {

// Ink-wash codex palette. Every presentation color should come from here
// (or from registry data mapped through a helper), never from raw literals in
// screen code.
inline const ImVec4 Ink900{0.055f, 0.067f, 0.075f, 1.00f}; // app background
inline const ImVec4 Ink800{0.082f, 0.102f, 0.110f, 1.00f}; // panel surface
inline const ImVec4 Ink700{0.114f, 0.141f, 0.149f, 1.00f}; // raised / hover
inline const ImVec4 Ink600{0.145f, 0.176f, 0.184f, 1.00f};

inline const ImVec4 Jade500{0.306f, 0.478f, 0.404f, 1.00f};
inline const ImVec4 Jade300{0.561f, 0.702f, 0.631f, 1.00f};
inline const ImVec4 Jade100{0.745f, 0.835f, 0.788f, 1.00f};

inline const ImVec4 Gold500{0.788f, 0.635f, 0.325f, 1.00f};
inline const ImVec4 Gold300{0.890f, 0.761f, 0.494f, 1.00f};
inline const ImVec4 Gold700{0.545f, 0.420f, 0.180f, 1.00f};

inline const ImVec4 Paper100{0.929f, 0.902f, 0.839f, 1.00f};
inline const ImVec4 Paper300{0.725f, 0.698f, 0.631f, 1.00f};
inline const ImVec4 Paper500{0.490f, 0.478f, 0.443f, 1.00f};

inline const ImVec4 Cinnabar{0.710f, 0.282f, 0.239f, 1.00f};
inline const ImVec4 Success{0.435f, 0.663f, 0.490f, 1.00f};
inline const ImVec4 Warning{0.820f, 0.604f, 0.290f, 1.00f};

// Potential-grade ramp (D to S).
inline const ImVec4 GradeD{0.725f, 0.698f, 0.631f, 1.00f};
inline const ImVec4 GradeC{0.435f, 0.663f, 0.490f, 1.00f};
inline const ImVec4 GradeB{0.450f, 0.700f, 0.950f, 1.00f};
inline const ImVec4 GradeA{0.780f, 0.550f, 0.950f, 1.00f};
inline const ImVec4 GradeS{0.890f, 0.761f, 0.494f, 1.00f};

inline const ImVec4 Transparent{0.0f, 0.0f, 0.0f, 0.0f};

// Spacing scale.
inline constexpr float Space1 = 4.0f;
inline constexpr float Space2 = 8.0f;
inline constexpr float Space3 = 12.0f;
inline constexpr float Space4 = 16.0f;
inline constexpr float Space5 = 24.0f;
inline constexpr float Space6 = 32.0f;

// Radii.
inline constexpr float RadiusSmall = 4.0f;
inline constexpr float RadiusPanel = 6.0f;
inline constexpr float RadiusWindow = 8.0f;

// Chrome sizes.
inline constexpr float TopBarHeight = 48.0f;
inline constexpr float RailWidthExpanded = 220.0f;
inline constexpr float RailWidthCollapsed = 64.0f;
inline constexpr float RailRowHeight = 38.0f;

// Font pixel sizes at 1.0 text scale.
inline constexpr float FontBody = 16.0f;
inline constexpr float FontBodySmall = 14.0f;
inline constexpr float FontHeading = 20.0f;
inline constexpr float FontTitle = 30.0f;
inline constexpr float FontIcon = 16.0f;

inline ImU32 toU32(const ImVec4& color) {
    return ImGui::ColorConvertFloat4ToU32(color);
}

inline ImVec4 withAlpha(const ImVec4& color, float alpha) {
    return ImVec4(color.x, color.y, color.z, alpha);
}

} // namespace terra::ui::tokens
