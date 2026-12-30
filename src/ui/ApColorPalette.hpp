// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

namespace linssid_ng {

[[nodiscard]] bool isDarkPalette(const QPalette& palette) noexcept;
[[nodiscard]] QColor colorForBssid(const QString& bssid, bool darkBackground = false);

} // namespace linssid_ng
