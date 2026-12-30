// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/NoticeBanner.hpp"

#include "ui/ApColorPalette.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>

namespace linssid_ng {

NoticeBanner::NoticeBanner(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("NoticeBanner"));
    setFrameShape(QFrame::NoFrame);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 6, 8, 6);
    layout->setSpacing(8);

    m_messageLabel = new QLabel(this);
    m_messageLabel->setWordWrap(true);
    layout->addWidget(m_messageLabel, 1);

    m_actionButton = new QPushButton(this);
    m_actionButton->hide();
    connect(m_actionButton, &QPushButton::clicked, this, [this]() {
        if (m_actionCallback) {
            auto cb = m_actionCallback;
            cb();
        }
        emit actionTriggered();
    });
    layout->addWidget(m_actionButton);

    auto* dismissBtn = new QToolButton(this);
    dismissBtn->setText(QStringLiteral("×"));
    dismissBtn->setToolTip(tr("Dismiss notice"));
    dismissBtn->setAutoRaise(true);
    connect(dismissBtn, &QToolButton::clicked, this, &NoticeBanner::dismiss);
    layout->addWidget(dismissBtn);

    refreshTheme();
    hide();
}

void NoticeBanner::showNotice(NoticeSeverity severity, const QString& message,
                              const QString& actionLabel, std::function<void()> actionCallback) {
    m_severity = severity;
    m_messageLabel->setText(message);
    m_actionCallback = std::move(actionCallback);

    if (!actionLabel.isEmpty()) {
        m_actionButton->setText(actionLabel);
        m_actionButton->show();
    } else {
        m_actionButton->clearFocus();
        m_actionButton->hide();
    }

    refreshTheme();
    show();
}

void NoticeBanner::dismiss() {
    m_actionCallback = {};
    hide();
    emit dismissed();
}

void NoticeBanner::refreshTheme() {
    const bool dark = isDarkPalette(palette());
    QString accent;
    QString bg;
    QString fg;

    switch (m_severity) {
    case NoticeSeverity::Info:
        accent = dark ? QStringLiteral("#60A5FA") : QStringLiteral("#2563EB");
        bg = dark ? QStringLiteral("#172554") : QStringLiteral("#EFF6FF");
        fg = dark ? QStringLiteral("#DBEAFE") : QStringLiteral("#1E3A8A");
        break;
    case NoticeSeverity::Warning:
        accent = dark ? QStringLiteral("#FBBF24") : QStringLiteral("#D97706");
        bg = dark ? QStringLiteral("#451A03") : QStringLiteral("#FFFBEB");
        fg = dark ? QStringLiteral("#FEF3C7") : QStringLiteral("#78350F");
        break;
    case NoticeSeverity::Error:
        accent = dark ? QStringLiteral("#F87171") : QStringLiteral("#DC2626");
        bg = dark ? QStringLiteral("#450A0A") : QStringLiteral("#FEF2F2");
        fg = dark ? QStringLiteral("#FEE2E2") : QStringLiteral("#7F1D1D");
        break;
    }

    setStyleSheet(QStringLiteral("#NoticeBanner { background-color: %1; border-left: 4px solid %2; "
                                 "border-bottom: 1px solid %2; }"
                                 "#NoticeBanner QLabel { color: %3; }")
                      .arg(bg, accent, fg));
}

QString NoticeBanner::message() const {
    return m_messageLabel->text();
}

NoticeSeverity NoticeBanner::severity() const noexcept {
    return m_severity;
}

QPushButton* NoticeBanner::actionButton() const noexcept {
    return m_actionButton;
}

} // namespace linssid_ng
