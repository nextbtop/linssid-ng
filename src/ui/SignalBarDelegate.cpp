// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/SignalBarDelegate.hpp"

#include "ui/ApTableModel.hpp"

#include <QPainter>
#include <algorithm>

namespace linssid_ng {

namespace {

QColor signalColor(double dbm) {
    if (dbm >= -55.0) {
        return QColor(0x16, 0xA3, 0x4A); // green
    }
    if (dbm >= -70.0) {
        return QColor(0xCA, 0x8A, 0x04); // amber
    }
    if (dbm >= -82.0) {
        return QColor(0xEA, 0x58, 0x0C); // orange
    }
    return QColor(0xDC, 0x26, 0x26); // red
}

} // namespace

SignalBarDelegate::SignalBarDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void SignalBarDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                              const QModelIndex& index) const {
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);

    painter->save();

    if ((opt.state & QStyle::State_Selected) != 0) {
        painter->fillRect(opt.rect, opt.palette.highlight());
    } else if ((opt.features & QStyleOptionViewItem::Alternate) != 0) {
        painter->fillRect(opt.rect, opt.palette.alternateBase());
    } else {
        painter->fillRect(opt.rect, opt.palette.base());
    }

    const double dbm = index.data(ApDataRole::SignalDbmRole).toDouble();
    const bool stale = index.data(ApDataRole::StaleRole).toBool();
    const double ratio = std::clamp((dbm + 95.0) / 60.0, 0.05, 1.0);

    const QRect barBounds = opt.rect.adjusted(4, 4, -4, -4);
    const int barWidth =
        std::max(4, static_cast<int>(static_cast<double>(barBounds.width()) * ratio));
    const QRect filledRect(barBounds.left(), barBounds.top(), barWidth, barBounds.height());

    QColor fillColor = signalColor(dbm);
    fillColor.setAlpha(stale ? 42 : ((opt.state & QStyle::State_Selected) != 0 ? 110 : 68));
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fillColor);
    painter->drawRoundedRect(filledRect, 3.0, 3.0);

    const QColor textColor = (opt.state & QStyle::State_Selected) != 0
                                 ? opt.palette.highlightedText().color()
                                 : (stale ? QColor(0x94, 0xA3, 0xB8) : opt.palette.text().color());
    painter->setPen(textColor);
    painter->setFont(opt.font);
    painter->drawText(opt.rect.adjusted(6, 0, -6, 0), Qt::AlignRight | Qt::AlignVCenter, opt.text);

    painter->restore();
}

} // namespace linssid_ng
