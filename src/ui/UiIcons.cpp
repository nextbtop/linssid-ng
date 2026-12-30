// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/UiIcons.hpp"

#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <array>

static void initLinssidUiResources() {
    Q_INIT_RESOURCE(linssid_ng_ui_resources);
    Q_INIT_RESOURCE(linssid_ng_ui_app_icon);
}

namespace linssid_ng {

namespace {

QPixmap renderTintedPixmap(QSvgRenderer& renderer, const QColor& color, int sizePx, int dpr) {
    const int pixelSize = sizePx * dpr;
    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, QRectF(0.0, 0.0, pixelSize, pixelSize));
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    painter.end();

    pixmap.setDevicePixelRatio(static_cast<qreal>(dpr));
    return pixmap;
}

} // namespace

QIcon makeTintedSvgIcon(const QString& resourcePath, const QColor& color, int sizePx) {
    initLinssidUiResources();

    QSvgRenderer renderer(resourcePath);
    if (!renderer.isValid()) {
        return {};
    }

    QIcon icon;
    icon.addPixmap(renderTintedPixmap(renderer, color, sizePx, 1));
    icon.addPixmap(renderTintedPixmap(renderer, color, sizePx, 2));
    return icon;
}

QIcon makeAppIcon() {
    initLinssidUiResources();

    QSvgRenderer renderer(QStringLiteral(":/linssid_ng/app/io.github.nextbtop.LinSSIDNG.svg"));
    if (!renderer.isValid()) {
        return {};
    }

    QIcon icon;
    constexpr std::array<int, 4> kSizes = {32, 64, 128, 256};
    for (int sz : kSizes) {
        QPixmap pixmap(sz, sz);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        renderer.render(&painter, QRectF(0.0, 0.0, sz, sz));
        painter.end();
        icon.addPixmap(pixmap);
    }
    return icon;
}

} // namespace linssid_ng
