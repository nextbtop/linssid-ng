// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QFrame>
#include <QString>
#include <cstdint>
#include <functional>

class QLabel;
class QPushButton;

namespace linssid_ng {

enum class NoticeSeverity : std::uint8_t {
    Info = 0,
    Warning,
    Error,
};

class NoticeBanner : public QFrame {
    Q_OBJECT

  public:
    explicit NoticeBanner(QWidget* parent = nullptr);

    void showNotice(NoticeSeverity severity, const QString& message,
                    const QString& actionLabel = {}, std::function<void()> actionCallback = {});
    void dismiss();
    void refreshTheme();

    [[nodiscard]] QString message() const;
    [[nodiscard]] NoticeSeverity severity() const noexcept;
    [[nodiscard]] QPushButton* actionButton() const noexcept;

  signals:
    void actionTriggered();
    void dismissed();

  private:
    NoticeSeverity m_severity = NoticeSeverity::Info;
    QLabel* m_messageLabel = nullptr;
    QPushButton* m_actionButton = nullptr;
    std::function<void()> m_actionCallback;
};

} // namespace linssid_ng
