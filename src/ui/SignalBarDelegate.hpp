// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStyledItemDelegate>

namespace linssid_ng {

class SignalBarDelegate : public QStyledItemDelegate {
    Q_OBJECT

  public:
    explicit SignalBarDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
};

} // namespace linssid_ng
