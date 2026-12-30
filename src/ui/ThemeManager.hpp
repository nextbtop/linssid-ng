// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QStringView>
#include <cstdint>

namespace linssid_ng {

enum class AppTheme : std::uint8_t {
    System = 0,
    Light,
    Dark,
};

void captureInitialSystemTheme();
void applyTheme(AppTheme theme);

[[nodiscard]] AppTheme currentTheme() noexcept;
[[nodiscard]] QString themeToString(AppTheme theme);
[[nodiscard]] AppTheme themeFromString(QStringView text) noexcept;

} // namespace linssid_ng
