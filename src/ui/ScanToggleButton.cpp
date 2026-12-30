// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/ScanToggleButton.hpp"

#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QSizePolicy>

namespace linssid_ng {

ScanToggleButton::ScanToggleButton(QWidget* parent) : QAbstractButton(parent) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    syncStateText();
}

QSize ScanToggleButton::sizeHint() const {
    return QSize(118, 32);
}

QSize ScanToggleButton::minimumSizeHint() const {
    return QSize(110, 30);
}

void ScanToggleButton::syncStateText() {
    if (isChecked()) {
        setText(tr("Stop"));
        setToolTip(tr("Stop scanning (F5)"));
    } else {
        setText(tr("Start"));
        setToolTip(tr("Start scanning (F5)"));
    }
    update();
}

void ScanToggleButton::checkStateSet() {
    QAbstractButton::checkStateSet();
    syncStateText();
}

void ScanToggleButton::nextCheckState() {
    QAbstractButton::nextCheckState();
    syncStateText();
}

void ScanToggleButton::enterEvent(QEnterEvent* event) {
    QAbstractButton::enterEvent(event);
    update();
}

void ScanToggleButton::leaveEvent(QEvent* event) {
    QAbstractButton::leaveEvent(event);
    update();
}

void ScanToggleButton::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF outer = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    const qreal outerRadius = outer.height() / 2.0;

    QColor topColor;
    QColor bottomColor;
    QColor shadowColor;
    QColor pillColor(0xFA, 0xFA, 0xFA);
    QColor inkColor;

    if (!isEnabled()) {
        topColor = QColor(0x94, 0xA3, 0xB8);
        bottomColor = QColor(0x64, 0x74, 0x8B);
        shadowColor = QColor(0x47, 0x55, 0x69, 95);
        pillColor = QColor(0xE2, 0xE8, 0xF0);
        inkColor = QColor(0x64, 0x74, 0x8B);
    } else if (isChecked()) {
        topColor = QColor(0xF0, 0x44, 0x38);
        bottomColor = QColor(0xCC, 0x1F, 0x1A);
        inkColor = QColor(0xD9, 0x20, 0x20);
        if (isDown()) {
            topColor = topColor.darker(114);
            bottomColor = bottomColor.darker(114);
            inkColor = inkColor.darker(112);
        } else if (underMouse()) {
            topColor = topColor.lighter(108);
            bottomColor = bottomColor.lighter(105);
        }
        shadowColor = bottomColor.darker(145);
        shadowColor.setAlpha(105);
    } else {
        topColor = QColor(0x44, 0xD1, 0x1B);
        bottomColor = QColor(0x1F, 0x9D, 0x0F);
        inkColor = QColor(0x1E, 0x9E, 0x10);
        if (isDown()) {
            topColor = topColor.darker(114);
            bottomColor = bottomColor.darker(114);
            inkColor = inkColor.darker(112);
        } else if (underMouse()) {
            topColor = topColor.lighter(108);
            bottomColor = bottomColor.lighter(105);
        }
        shadowColor = bottomColor.darker(145);
        shadowColor.setAlpha(105);
    }

    // Outer capsule
    QLinearGradient capsuleGrad(outer.topLeft(), outer.bottomLeft());
    capsuleGrad.setColorAt(0.0, topColor);
    capsuleGrad.setColorAt(1.0, bottomColor);

    QPainterPath capsulePath;
    capsulePath.addRoundedRect(outer, outerRadius, outerRadius);
    painter.fillPath(capsulePath, capsuleGrad);
    painter.setPen(QPen(bottomColor.darker(122), 1.0));
    painter.drawPath(capsulePath);

    // Inner geometry: left pill + right circular medallion
    constexpr qreal kPad = 3.0;
    constexpr qreal kGap = 3.5;
    const qreal innerDiameter = outer.height() - (2.0 * kPad);
    const QRectF circleRect(outer.right() - kPad - innerDiameter, outer.top() + kPad, innerDiameter,
                            innerDiameter);
    const QRectF pillRect(outer.left() + kPad, outer.top() + kPad,
                          circleRect.left() - kGap - (outer.left() + kPad), innerDiameter);
    const qreal pillRadius = innerDiameter / 2.0;

    // Subtle inset long-shadow accent clipped inside outer capsule
    painter.save();
    painter.setClipPath(capsulePath);
    painter.setPen(Qt::NoPen);
    painter.setBrush(shadowColor);
    painter.drawRoundedRect(pillRect.translated(1.0, 1.4), pillRadius, pillRadius);
    painter.drawEllipse(circleRect.translated(1.0, 1.4));
    painter.restore();

    // Inner crisp white pill and circle
    painter.setPen(Qt::NoPen);
    painter.setBrush(pillColor);
    painter.drawRoundedRect(pillRect, pillRadius, pillRadius);
    painter.drawEllipse(circleRect);

    // Bold uppercase START / STOP label
    QFont labelFont = font();
    labelFont.setBold(true);
    labelFont.setPointSizeF(9.5);
    painter.setFont(labelFont);
    painter.setPen(inkColor);
    painter.drawText(pillRect.adjusted(0.0, -0.5, 0.0, 0.0), Qt::AlignCenter,
                     isChecked() ? tr("STOP") : tr("START"));

    // Right medallion icon: Play triangle (START) or Stop rounded square (STOP)
    const QPointF center = circleRect.center();
    painter.setBrush(inkColor);
    if (isChecked()) {
        const qreal side = innerDiameter * 0.40;
        const QRectF stopRect(center.x() - side / 2.0, center.y() - side / 2.0, side, side);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(stopRect, 1.5, 1.5);
    } else {
        const qreal triH = innerDiameter * 0.46;
        const qreal triW = triH * 0.88;
        const qreal shiftX = innerDiameter * 0.05;
        QPainterPath playPath;
        playPath.moveTo(center.x() - triW / 2.0 + shiftX, center.y() - triH / 2.0);
        playPath.lineTo(center.x() + triW / 2.0 + shiftX, center.y());
        playPath.lineTo(center.x() - triW / 2.0 + shiftX, center.y() + triH / 2.0);
        playPath.closeSubpath();
        painter.setPen(QPen(inkColor, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(playPath);
    }

    // Subtle focus ring
    if (hasFocus()) {
        QColor ringColor = palette().color(QPalette::Highlight);
        ringColor.setAlpha(185);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(ringColor, 1.5));
        painter.drawRoundedRect(outer.adjusted(-0.5, -0.5, 0.5, 0.5), outerRadius + 0.5,
                                outerRadius + 0.5);
    }
}

} // namespace linssid_ng
