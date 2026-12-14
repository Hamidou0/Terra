#include "Visuals.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace terra::ui::visuals {
namespace {

constexpr float kTwoPi = 6.28318530718f;

float unitSin(float time, float phase, float speed) {
    return std::sin(time * speed + phase);
}

ImU32 scaleAlpha(ImU32 color, float factor) {
    const int alpha = static_cast<int>(((color >> IM_COL32_A_SHIFT) & 0xff) *
        std::clamp(factor, 0.0f, 1.0f));
    return (color & ~IM_COL32_A_MASK) |
        (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT);
}

ImVec2 lerp(ImVec2 a, ImVec2 b, float t) {
    return ImVec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
}

bool contains(const std::string& text, const char* needle) {
    return text.find(needle) != std::string::npos;
}

} // namespace

float hash01(std::string_view text, unsigned salt) {
    std::uint32_t hash = 2166136261u;
    for (const char ch : text) {
        hash ^= static_cast<unsigned char>(ch);
        hash *= 16777619u;
    }
    hash ^= salt;
    hash *= 16777619u;
    hash ^= hash >> 13;
    hash *= 0x5bd1e995u;
    hash ^= hash >> 15;
    return static_cast<float>(hash & 0xffffu) / 65535.0f;
}

ImVec4 shade(const ImVec4& color, float factor) {
    return ImVec4(std::clamp(color.x * factor, 0.0f, 1.0f),
        std::clamp(color.y * factor, 0.0f, 1.0f),
        std::clamp(color.z * factor, 0.0f, 1.0f), color.w);
}

ImU32 toU32(const ImVec4& color) { return ImGui::ColorConvertFloat4ToU32(color); }

ImU32 withAlpha(const ImVec4& color, float alpha) {
    ImVec4 copy = color;
    copy.w = alpha;
    return ImGui::ColorConvertFloat4ToU32(copy);
}

void texturedQuad(ImDrawList* draw, ImTextureID texture, const ImVec2 quad[4],
                  const ImVec2 uv[4], ImU32 tint, ImU32 fallback) {
    if (draw == nullptr) return;
    if (texture != 0) {
        draw->AddImageQuad(texture, quad[0], quad[1], quad[2], quad[3],
            uv[0], uv[1], uv[2], uv[3], tint);
        return;
    }
    draw->AddQuadFilled(quad[0], quad[1], quad[2], quad[3], fallback);
}

void flame(ImDrawList* draw, ImVec2 base, float height, float time, float phase,
           ImU32 outer, ImU32 mid, ImU32 core) {
    if (draw == nullptr || height <= 0.0f) return;
    const float flicker = 0.86f + 0.10f * unitSin(time, phase, 9.0f) +
        0.04f * unitSin(time, phase * 1.7f, 23.0f);
    const float h = height * flicker;
    const float sway = unitSin(time, phase, 5.0f) * h * 0.10f;
    const float half = h * 0.20f;

    draw->AddCircleFilled(ImVec2(base.x, base.y), half * 1.5f,
        scaleAlpha(outer, 0.18f), 12);
    draw->AddCircleFilled(ImVec2(base.x, base.y), half, outer, 10);
    draw->AddTriangleFilled(ImVec2(base.x - half, base.y),
        ImVec2(base.x + half, base.y), ImVec2(base.x + sway, base.y - h), outer);

    const float midHalf = half * 0.62f;
    draw->AddCircleFilled(ImVec2(base.x, base.y), midHalf, mid, 10);
    draw->AddTriangleFilled(ImVec2(base.x - midHalf, base.y),
        ImVec2(base.x + midHalf, base.y),
        ImVec2(base.x + sway * 0.7f, base.y - h * 0.66f), mid);

    const float coreHalf = half * 0.30f;
    draw->AddCircleFilled(ImVec2(base.x, base.y - h * 0.05f), coreHalf, core, 8);
}

void smoke(ImDrawList* draw, ImVec2 origin, float size, float time, float phase,
           ImU32 color) {
    if (draw == nullptr || size <= 0.0f) return;
    for (int i = 0; i < 3; ++i) {
        const float raw = time * 0.30f + phase + static_cast<float>(i) / 3.0f;
        const float t = raw - std::floor(raw);
        const float drift = std::sin(t * 6.0f + phase) * size * 0.14f;
        const ImVec2 center{origin.x + drift, origin.y - t * size * 1.8f};
        const float radius = size * (0.10f + 0.20f * t);
        draw->AddCircleFilled(center, radius,
            scaleAlpha(color, (1.0f - t) * 0.7f), 10);
    }
}

void tree(ImDrawList* draw, ImVec2 base, float size, float time, float phase,
          ImU32 canopy, ImU32 canopyLight, ImU32 trunk, ImU32 outline) {
    if (draw == nullptr || size <= 0.0f) return;
    const float sway = unitSin(time, phase, 0.9f) * size * 0.03f;
    draw->AddRectFilled(ImVec2(base.x - size * 0.06f, base.y - size * 0.42f),
        ImVec2(base.x + size * 0.06f, base.y), trunk);
    // Ink outline first, then the canopy so the silhouette reads on the floor.
    const ImVec2 centers[3] = {
        {base.x, base.y - size * 0.62f},
        {base.x - size * 0.20f + sway, base.y - size * 0.46f},
        {base.x + size * 0.20f + sway, base.y - size * 0.48f},
    };
    for (const auto& center : centers)
        draw->AddCircleFilled(center, size * 0.31f, outline, 12);
    for (const auto& center : centers)
        draw->AddCircleFilled(center, size * 0.28f, canopy, 12);
    draw->AddCircleFilled(ImVec2(centers[0].x - size * 0.08f,
        centers[0].y - size * 0.08f), size * 0.14f, canopyLight, 10);
}

void figure(ImDrawList* draw, ImVec2 feet, float height, ImU32 robe, ImU32 trim,
            ImU32 skin, float facing, float bob, ImU32 outline) {
    if (draw == nullptr || height <= 0.0f) return;
    const float top = feet.y - height + bob;
    const float shoulderY = top + height * 0.34f;
    const float headRadius = height * 0.15f;
    const float headX = feet.x + std::clamp(facing, -1.0f, 1.0f) * height * 0.05f;
    const ImVec2 head(headX, top + headRadius * 0.9f);

    draw->AddCircleFilled(ImVec2(feet.x, feet.y), height * 0.20f,
        IM_COL32(10, 12, 14, 90), 10);
    // Robe: shoulders narrower than the hem.
    draw->AddQuadFilled(ImVec2(feet.x - height * 0.10f, shoulderY),
        ImVec2(feet.x + height * 0.10f, shoulderY),
        ImVec2(feet.x + height * 0.17f, feet.y),
        ImVec2(feet.x - height * 0.17f, feet.y), robe);
    draw->AddLine(ImVec2(feet.x - height * 0.10f, shoulderY),
        ImVec2(feet.x - height * 0.17f, feet.y), outline, 1.0f);
    draw->AddLine(ImVec2(feet.x + height * 0.10f, shoulderY),
        ImVec2(feet.x + height * 0.17f, feet.y), outline, 1.0f);
    // Sash.
    draw->AddLine(ImVec2(feet.x - height * 0.12f, shoulderY + height * 0.22f),
        ImVec2(feet.x + height * 0.12f, shoulderY + height * 0.22f), trim,
        std::max(1.0f, height * 0.05f));
    draw->AddCircleFilled(head, headRadius, skin, 12);
    draw->AddCircle(head, headRadius, outline, 12, 1.0f);
    // Cap / topknot.
    draw->AddCircleFilled(ImVec2(head.x, head.y - headRadius * 0.75f),
        headRadius * 0.45f, trim, 8);
}

void crop(ImDrawList* draw, ImVec2 bedMin, ImVec2 bedMax, const std::string& cropId,
          float growth, bool ready, float time, float moisture01) {
    if (draw == nullptr) return;
    const float width = bedMax.x - bedMin.x;
    const float height = bedMax.y - bedMin.y;
    if (width <= 2.0f || height <= 2.0f) return;
    const float g = std::clamp(growth, 0.0f, 1.0f);

    // Wet soil reads darker and cooler.
    if (moisture01 > 0.01f) {
        draw->AddRectFilled(bedMin, bedMax,
            IM_COL32(20, 40, 60, static_cast<int>(60.0f * moisture01)), 3.0f);
    }

    const bool wheat = contains(cropId, "wheat");
    const bool spirit = contains(cropId, "spirit");
    const bool rice = contains(cropId, "rice") && !spirit;

    ImU32 stem = IM_COL32(130, 158, 96, 255);
    ImU32 head = IM_COL32(224, 196, 108, 255);
    if (rice) { stem = IM_COL32(96, 150, 104, 255); head = IM_COL32(188, 210, 132, 255); }
    if (spirit) {
        stem = IM_COL32(104, 142, 178, 255);
        head = IM_COL32(168, 206, 240, 255);
    }
    if (ready) {
        head = wheat ? IM_COL32(245, 210, 96, 255)
                     : (spirit ? IM_COL32(196, 230, 255, 255)
                               : IM_COL32(214, 236, 156, 255));
    }
    if (g < 0.02f) return;

    const float baseY = bedMax.y - 2.0f;
    const int stalks = 4;
    for (int i = 0; i < stalks; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(stalks);
        const float x = bedMin.x + width * (0.14f + 0.72f * t);
        const float variation = 0.8f + hash01(cropId, static_cast<unsigned>(i)) * 0.4f;
        const float stalkHeight = height * (0.28f + 0.62f * g) * variation;
        const float sway = std::sin(time * 1.4f + static_cast<float>(i)) * stalkHeight * 0.05f;
        const ImVec2 tip{x + sway, baseY - stalkHeight};
        draw->AddLine(ImVec2(x, baseY), tip, stem, std::max(1.0f, width * 0.014f));
        // Leaves.
        if (g > 0.25f) {
            const float leafY = baseY - stalkHeight * 0.45f;
            draw->AddLine(ImVec2(x, leafY), ImVec2(x - width * 0.08f, leafY - height * 0.06f),
                stem, 1.0f);
            draw->AddLine(ImVec2(x, leafY), ImVec2(x + width * 0.08f, leafY - height * 0.05f),
                stem, 1.0f);
        }
        // Grain head.
        if (g > 0.55f) {
            const float grainScale = (g - 0.55f) / 0.45f;
            const int grains = 3;
            for (int k = 0; k < grains; ++k) {
                const float gy = tip.y + stalkHeight * 0.07f * static_cast<float>(k);
                draw->AddCircleFilled(ImVec2(tip.x + (k % 2 == 0 ? -1.0f : 1.0f) *
                    width * 0.012f, gy), std::max(0.8f, width * 0.018f * grainScale),
                    head, 6);
            }
        }
        if (spirit && ready) {
            draw->AddCircleFilled(tip, width * 0.06f, IM_COL32(150, 210, 255, 40), 10);
            draw->AddCircleFilled(tip, width * 0.025f, IM_COL32(210, 240, 255, 120), 8);
        }
    }
}

void waterShimmer(ImDrawList* draw, const ImVec2 quad[4], float time, float phase,
                  ImU32 glint) {
    if (draw == nullptr) return;
    for (int i = 0; i < 3; ++i) {
        const float drift = std::sin(time * 1.1f + phase + static_cast<float>(i) * 1.7f) * 0.10f;
        const float t = std::clamp(0.28f + static_cast<float>(i) * 0.24f + drift, 0.05f, 0.95f);
        const ImVec2 left = lerp(quad[0], quad[3], t);
        const ImVec2 right = lerp(quad[1], quad[2], t);
        const float span = 0.30f + 0.20f * std::sin(time * 0.7f + static_cast<float>(i));
        const ImVec2 a = lerp(left, right, 0.5f - span * 0.5f);
        const ImVec2 b = lerp(left, right, 0.5f + span * 0.5f);
        draw->AddLine(a, b, scaleAlpha(glint, 0.35f + 0.25f * std::sin(time + static_cast<float>(i))),
            std::max(1.0f, std::abs(right.x - left.x) * 0.02f));
    }
}

void lantern(ImDrawList* draw, ImVec2 pos, float size, float time, float phase,
             bool lit) {
    if (draw == nullptr || size <= 0.0f) return;
    const float flicker = 0.85f + 0.15f * unitSin(time, phase, 11.0f);
    if (lit) {
        draw->AddCircleFilled(pos, size * 2.1f * flicker,
            IM_COL32(255, 190, 90, 26), 12);
        draw->AddCircleFilled(pos, size * 1.1f * flicker,
            IM_COL32(255, 205, 110, 52), 10);
    }
    draw->AddRectFilled(ImVec2(pos.x - size * 0.5f, pos.y - size * 0.75f),
        ImVec2(pos.x + size * 0.5f, pos.y + size * 0.75f),
        lit ? IM_COL32(240, 190, 96, 255) : IM_COL32(120, 110, 90, 255), size * 0.3f);
    draw->AddRect(ImVec2(pos.x - size * 0.5f, pos.y - size * 0.75f),
        ImVec2(pos.x + size * 0.5f, pos.y + size * 0.75f),
        IM_COL32(60, 44, 30, 220), size * 0.3f);
    draw->AddRectFilled(ImVec2(pos.x - size * 0.6f, pos.y - size * 0.95f),
        ImVec2(pos.x + size * 0.6f, pos.y - size * 0.7f), IM_COL32(70, 52, 34, 255));
    if (lit) {
        draw->AddTriangleFilled(ImVec2(pos.x - size * 0.22f, pos.y + size * 0.3f),
            ImVec2(pos.x + size * 0.22f, pos.y + size * 0.3f),
            ImVec2(pos.x + std::sin(time * 4.0f + phase) * size * 0.1f,
                pos.y - size * 0.35f * flicker), IM_COL32(255, 220, 130, 220));
    }
}

} // namespace terra::ui::visuals
