// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ApColorPalette.hpp"

#include <array>
#include <cstdint>

namespace linssid_ng {

namespace {

inline constexpr std::array<std::uint32_t, 16> kBasePalette = {
    0x2563EB, // royal blue
    0xDC2626, // crimson
    0x059669, // emerald
    0xD97706, // amber
    0x7C3AED, // violet
    0x0891B2, // cyan
    0xDB2777, // magenta
    0x65A30D, // lime
    0xEA580C, // orange
    0x4F46E5, // indigo
    0x0D9488, // teal
    0xBE123C, // rose
    0x9333EA, // purple
    0x0284C7, // sky
    0xCA8A04, // gold
    0x475569, // slate
};

std::uint32_t fnv1aHash(const QString& text) noexcept {
    std::uint32_t hash = 2166136261U;
    for (QChar ch : text) {
        const auto code = static_cast<std::uint32_t>(ch.toUpper().unicode());
        hash ^= (code & 0xFFU);
        hash *= 16777619U;
        hash ^= ((code >> 8U) & 0xFFU);
        hash *= 16777619U;
    }
    return hash;
}

} // namespace

bool isDarkPalette(const QPalette& palette) noexcept {
    return palette.color(QPalette::Window).lightness() < 128;
}

QColor colorForBssid(const QString& bssid, bool darkBackground) {
    const std::uint32_t idx =
        fnv1aHash(bssid.trimmed()) % static_cast<std::uint32_t>(kBasePalette.size());
    const std::uint32_t rgb = kBasePalette[idx];
    QColor color(static_cast<int>((rgb >> 16U) & 0xFFU), static_cast<int>((rgb >> 8U) & 0xFFU),
                 static_cast<int>(rgb & 0xFFU));

    if (darkBackground) {
        if (color.lightness() < 145) {
            color = color.lighter(130);
        }
    } else {
        if (color.lightness() > 135) {
            color = color.darker(118);
        }
    }
    return color;
}

} // namespace linssid_ng
