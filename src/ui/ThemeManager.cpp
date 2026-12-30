// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ThemeManager.hpp"

#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>

namespace linssid_ng {

namespace {

struct ThemeState {
    bool captured = false;
    QString systemStyleName;
    QPalette systemPalette;
    AppTheme activeTheme = AppTheme::System;
};

ThemeState& state() {
    static ThemeState s;
    return s;
}

QPalette makeLightPalette() {
    QPalette p;
    p.setColor(QPalette::Window, QColor(0xF8, 0xFA, 0xFC));
    p.setColor(QPalette::WindowText, QColor(0x0F, 0x17, 0x2A));
    p.setColor(QPalette::Base, QColor(0xFF, 0xFF, 0xFF));
    p.setColor(QPalette::AlternateBase, QColor(0xF1, 0xF5, 0xF9));
    p.setColor(QPalette::ToolTipBase, QColor(0x0F, 0x17, 0x2A));
    p.setColor(QPalette::ToolTipText, QColor(0xF8, 0xFA, 0xFC));
    p.setColor(QPalette::Text, QColor(0x0F, 0x17, 0x2A));
    p.setColor(QPalette::Button, QColor(0xE2, 0xE8, 0xF0));
    p.setColor(QPalette::ButtonText, QColor(0x0F, 0x17, 0x2A));
    p.setColor(QPalette::BrightText, QColor(0xDC, 0x26, 0x26));
    p.setColor(QPalette::Link, QColor(0x25, 0x63, 0xEB));
    p.setColor(QPalette::Highlight, QColor(0x25, 0x63, 0xEB));
    p.setColor(QPalette::HighlightedText, QColor(0xFF, 0xFF, 0xFF));
    p.setColor(QPalette::PlaceholderText, QColor(0x64, 0x74, 0x8B));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x94, 0xA3, 0xB8));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x94, 0xA3, 0xB8));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x94, 0xA3, 0xB8));
    return p;
}

QPalette makeDarkPalette() {
    QPalette p;
    p.setColor(QPalette::Window, QColor(0x11, 0x18, 0x27));
    p.setColor(QPalette::WindowText, QColor(0xE5, 0xE7, 0xEB));
    p.setColor(QPalette::Base, QColor(0x0B, 0x12, 0x20));
    p.setColor(QPalette::AlternateBase, QColor(0x16, 0x20, 0x33));
    p.setColor(QPalette::ToolTipBase, QColor(0x1F, 0x29, 0x37));
    p.setColor(QPalette::ToolTipText, QColor(0xF9, 0xFA, 0xFB));
    p.setColor(QPalette::Text, QColor(0xE5, 0xE7, 0xEB));
    p.setColor(QPalette::Button, QColor(0x1F, 0x29, 0x37));
    p.setColor(QPalette::ButtonText, QColor(0xE5, 0xE7, 0xEB));
    p.setColor(QPalette::BrightText, QColor(0xF8, 0x71, 0x71));
    p.setColor(QPalette::Link, QColor(0x60, 0xA5, 0xFA));
    p.setColor(QPalette::Highlight, QColor(0x3B, 0x82, 0xF6));
    p.setColor(QPalette::HighlightedText, QColor(0xFF, 0xFF, 0xFF));
    p.setColor(QPalette::PlaceholderText, QColor(0x94, 0xA3, 0xB8));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6B, 0x72, 0x80));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6B, 0x72, 0x80));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6B, 0x72, 0x80));
    return p;
}

} // namespace

void captureInitialSystemTheme() {
    ThemeState& s = state();
    if (s.captured || qApp == nullptr) {
        return;
    }
    s.captured = true;
    s.systemPalette = qApp->palette();
    if (qApp->style() != nullptr) {
        s.systemStyleName = qApp->style()->objectName();
    }
}

void applyTheme(AppTheme theme) {
    captureInitialSystemTheme();
    ThemeState& s = state();
    s.activeTheme = theme;

    if (qApp == nullptr) {
        return;
    }

    switch (theme) {
    case AppTheme::System:
        if (!s.systemStyleName.isEmpty()) {
            if (QStyle* sysStyle = QStyleFactory::create(s.systemStyleName)) {
                qApp->setStyle(sysStyle);
            }
        }
        qApp->setPalette(s.systemPalette);
        break;
    case AppTheme::Light:
        if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
            qApp->setStyle(fusion);
        }
        qApp->setPalette(makeLightPalette());
        break;
    case AppTheme::Dark:
        if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
            qApp->setStyle(fusion);
        }
        qApp->setPalette(makeDarkPalette());
        break;
    }
}

AppTheme currentTheme() noexcept {
    return state().activeTheme;
}

QString themeToString(AppTheme theme) {
    switch (theme) {
    case AppTheme::System:
        return QStringLiteral("system");
    case AppTheme::Light:
        return QStringLiteral("light");
    case AppTheme::Dark:
        return QStringLiteral("dark");
    }
    return QStringLiteral("system");
}

AppTheme themeFromString(QStringView text) noexcept {
    if (text == u"light") {
        return AppTheme::Light;
    }
    if (text == u"dark") {
        return AppTheme::Dark;
    }
    return AppTheme::System;
}

} // namespace linssid_ng
