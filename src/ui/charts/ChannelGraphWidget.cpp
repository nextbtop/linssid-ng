// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/charts/ChannelGraphWidget.hpp"

#include "ui/ApColorPalette.hpp"
#include "ui/ApFilterProxyModel.hpp"
#include "ui/ApTableModel.hpp"

#include <QFont>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>

namespace linssid_ng {

namespace {

inline constexpr double kMinDbm = -100.0;
inline constexpr double kMaxDbm = -20.0;
inline constexpr double kLeftMargin = 54.0;
inline constexpr double kRightMargin = 18.0;
inline constexpr double kTopMargin = 26.0;
inline constexpr double kBottomMargin = 38.0;

QPainterPath buildSpectrumMaskPath(double lowX, double highX, double peakY, double baseY,
                                   bool closeBaseline) {
    const double span = std::max(6.0, highX - lowX);
    const double shoulder = std::clamp(span * 0.16, 4.0, span * 0.42);
    const double flatLeft = lowX + shoulder;
    const double flatRight = highX - shoulder;

    QPainterPath path;
    path.moveTo(lowX, baseY);
    path.cubicTo(lowX + shoulder * 0.35, baseY, lowX + shoulder * 0.35, peakY, flatLeft, peakY);
    path.lineTo(flatRight, peakY);
    path.cubicTo(highX - shoulder * 0.35, peakY, highX - shoulder * 0.35, baseY, highX, baseY);
    if (closeBaseline) {
        path.lineTo(lowX, baseY);
        path.closeSubpath();
    }
    return path;
}

bool rectIntersectsAny(const QRectF& candidate, const std::vector<QRectF>& placed) {
    for (const QRectF& existing : placed) {
        if (candidate.intersects(existing)) {
            return true;
        }
    }
    return false;
}

} // namespace

ChannelGraphWidget::ChannelGraphWidget(WifiBand band, QWidget* parent)
    : QWidget(parent), m_band(band) {
    switch (m_band) {
    case WifiBand::Band24GHz:
        m_fullMinMHz = 2398.0;
        m_fullMaxMHz = 2498.0;
        m_minSpanMHz = 40.0;
        break;
    case WifiBand::Band5GHz:
        m_fullMinMHz = 5150.0;
        m_fullMaxMHz = 5905.0;
        m_minSpanMHz = 80.0;
        break;
    case WifiBand::Band6GHz:
        m_fullMinMHz = 5925.0;
        m_fullMaxMHz = 7125.0;
        m_minSpanMHz = 120.0;
        break;
    case WifiBand::Unknown:
        m_fullMinMHz = 2398.0;
        m_fullMaxMHz = 2498.0;
        m_minSpanMHz = 40.0;
        break;
    }
    m_viewMinMHz = m_fullMinMHz;
    m_viewMaxMHz = m_fullMaxMHz;

    setMouseTracking(true);
    setMinimumHeight(200);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ChannelGraphWidget::setModels(const ApTableModel* model, const ApFilterProxyModel* proxy) {
    m_model = model;
    m_proxy = proxy;
    update();
}

void ChannelGraphWidget::setSelectedBssid(const QString& bssid) {
    if (m_selectedBssid == bssid) {
        return;
    }
    m_selectedBssid = bssid;
    update();
}

QString ChannelGraphWidget::selectedBssid() const {
    return m_selectedBssid;
}

WifiBand ChannelGraphWidget::band() const noexcept {
    return m_band;
}

int ChannelGraphWidget::plottedCount() const {
    return static_cast<int>(collectPlottedEntries().size());
}

void ChannelGraphWidget::resetZoom() {
    m_viewMinMHz = m_fullMinMHz;
    m_viewMaxMHz = m_fullMaxMHz;
    update();
}

void ChannelGraphWidget::zoomBy(double factor, double anchorFreqMHz) {
    const double currentSpan = m_viewMaxMHz - m_viewMinMHz;
    const double fullSpan = m_fullMaxMHz - m_fullMinMHz;
    const double newSpan = std::clamp(currentSpan * factor, m_minSpanMHz, fullSpan);
    const double anchorRatio = std::clamp((anchorFreqMHz - m_viewMinMHz) / currentSpan, 0.0, 1.0);
    m_viewMinMHz = anchorFreqMHz - newSpan * anchorRatio;
    m_viewMaxMHz = m_viewMinMHz + newSpan;
    clampView();
    update();
}

double ChannelGraphWidget::viewMinMHz() const noexcept {
    return m_viewMinMHz;
}

double ChannelGraphWidget::viewMaxMHz() const noexcept {
    return m_viewMaxMHz;
}

QString ChannelGraphWidget::bssidAtPoint(const QPointF& pos) const {
    for (auto it = m_renderedCurves.crbegin(); it != m_renderedCurves.crend(); ++it) {
        if (it->fillPath.contains(pos)) {
            return it->bssid;
        }
    }
    return {};
}

QRectF ChannelGraphWidget::plotRect() const {
    const double w = std::max(80.0, static_cast<double>(width()) - kLeftMargin - kRightMargin);
    const double h = std::max(60.0, static_cast<double>(height()) - kTopMargin - kBottomMargin);
    return QRectF(kLeftMargin, kTopMargin, w, h);
}

double ChannelGraphWidget::freqToX(double freqMHz, const QRectF& plot) const noexcept {
    const double span = std::max(1.0, m_viewMaxMHz - m_viewMinMHz);
    return plot.left() + ((freqMHz - m_viewMinMHz) / span) * plot.width();
}

double ChannelGraphWidget::xToFreq(double x, const QRectF& plot) const noexcept {
    const double span = m_viewMaxMHz - m_viewMinMHz;
    const double ratio = (x - plot.left()) / std::max(1.0, plot.width());
    return m_viewMinMHz + ratio * span;
}

double ChannelGraphWidget::dbmToY(double dbm, const QRectF& plot) const noexcept {
    const double ratio = (dbm - kMinDbm) / (kMaxDbm - kMinDbm);
    return plot.bottom() - ratio * plot.height();
}

bool ChannelGraphWidget::isZoomed() const noexcept {
    return (m_viewMaxMHz - m_viewMinMHz) < ((m_fullMaxMHz - m_fullMinMHz) - 1.0);
}

std::vector<const TrackedAccessPoint*> ChannelGraphWidget::collectPlottedEntries() const {
    std::vector<const TrackedAccessPoint*> result;
    if (m_model == nullptr || m_proxy == nullptr) {
        return result;
    }

    const int rows = m_proxy->rowCount();
    for (int row = 0; row < rows; ++row) {
        const QModelIndex proxyIdx = m_proxy->index(row, 0);
        const QModelIndex sourceIdx = m_proxy->mapToSource(proxyIdx);
        const TrackedAccessPoint* tracked = m_model->entryAt(sourceIdx.row());
        if (tracked == nullptr || !tracked->plotEnabled || tracked->ap.band != m_band) {
            continue;
        }
        result.push_back(tracked);
    }
    return result;
}

void ChannelGraphWidget::clampView() {
    const double fullSpan = m_fullMaxMHz - m_fullMinMHz;
    double span = std::clamp(m_viewMaxMHz - m_viewMinMHz, m_minSpanMHz, fullSpan);
    if (m_viewMinMHz < m_fullMinMHz) {
        m_viewMinMHz = m_fullMinMHz;
        m_viewMaxMHz = m_viewMinMHz + span;
    }
    if (m_viewMaxMHz > m_fullMaxMHz) {
        m_viewMaxMHz = m_fullMaxMHz;
        m_viewMinMHz = m_viewMaxMHz - span;
    }
    if (m_viewMinMHz < m_fullMinMHz) {
        m_viewMinMHz = m_fullMinMHz;
    }
}

void ChannelGraphWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    const bool dark = isDarkPalette(palette());
    const QColor outerBg = palette().color(QPalette::Window);
    const QColor canvasBg = dark ? QColor(0x0D, 0x14, 0x22) : QColor(0xFF, 0xFF, 0xFF);
    const QColor gridColor = dark ? QColor(0x23, 0x30, 0x46) : QColor(0xE2, 0xE8, 0xF0);
    const QColor axisColor = dark ? QColor(0x47, 0x55, 0x69) : QColor(0x94, 0xA3, 0xB8);
    const QColor textColor = dark ? QColor(0xCB, 0xD5, 0xE1) : QColor(0x33, 0x41, 0x55);
    const QColor mutedText = dark ? QColor(0x64, 0x74, 0x8B) : QColor(0x64, 0x74, 0x8B);

    painter.fillRect(rect(), outerBg);
    const QRectF plot = plotRect();
    painter.fillRect(plot, canvasBg);

    // Band-specific background regions (DFS on 5 GHz)
    painter.save();
    painter.setClipRect(plot);
    if (m_band == WifiBand::Band5GHz) {
        const QColor dfsFill = dark ? QColor(0xF5, 0x9E, 0x0B, 22) : QColor(0xF5, 0x9E, 0x0B, 28);
        const QColor dfsLabel =
            dark ? QColor(0xFB, 0xBF, 0x24, 150) : QColor(0xB4, 0x53, 0x09, 175);
        constexpr std::array<std::pair<double, double>, 2> kDfsRanges = {{
            {5250.0, 5330.0},
            {5490.0, 5730.0},
        }};
        QFont dfsFont = font();
        dfsFont.setPointSizeF(7.5);
        dfsFont.setBold(true);
        painter.setFont(dfsFont);
        for (const auto& [lowF, highF] : kDfsRanges) {
            const double x0 = freqToX(lowF, plot);
            const double x1 = freqToX(highF, plot);
            if (x1 < plot.left() || x0 > plot.right()) {
                continue;
            }
            const QRectF zone(x0, plot.top(), x1 - x0, plot.height());
            painter.fillRect(zone, dfsFill);
            painter.setPen(dfsLabel);
            painter.drawText(zone.adjusted(4, 4, -4, -4), Qt::AlignTop | Qt::AlignHCenter,
                             tr("DFS"));
        }
    }

    // Horizontal dBm grid
    QFont axisFont = font();
    axisFont.setPointSizeF(8.0);
    painter.setFont(axisFont);
    for (int dbm = -90; dbm <= -20; dbm += 10) {
        const double y = dbmToY(static_cast<double>(dbm), plot);
        painter.setPen(QPen(gridColor, 1.0, (dbm % 20 == 0) ? Qt::SolidLine : Qt::DotLine));
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
    }

    // Vertical channel grid
    std::vector<int> channels;
    if (m_band == WifiBand::Band24GHz) {
        for (int ch = 1; ch <= 14; ++ch) {
            channels.push_back(ch);
        }
    } else if (m_band == WifiBand::Band5GHz) {
        channels = {36,  40,  44,  48,  52,  56,  60,  64,  100, 104, 108, 112, 116, 120,
                    124, 128, 132, 136, 140, 144, 149, 153, 157, 161, 165, 169, 173, 177};
    } else if (m_band == WifiBand::Band6GHz) {
        for (int ch = 1; ch <= 233; ch += 4) {
            channels.push_back(ch);
        }
    }

    for (int ch : channels) {
        const double freq = static_cast<double>(channelToFrequency(m_band, ch));
        const double x = freqToX(freq, plot);
        if (x < plot.left() - 1.0 || x > plot.right() + 1.0) {
            continue;
        }
        bool emphasize = false;
        if (m_band == WifiBand::Band24GHz && (ch == 1 || ch == 6 || ch == 11)) {
            emphasize = true;
        } else if (m_band == WifiBand::Band6GHz && is6GHzPscChannel(ch)) {
            emphasize = true;
        }
        painter.setPen(QPen(emphasize ? (dark ? QColor(0x33, 0x41, 0x55) : QColor(0xCB, 0xD5, 0xE1))
                                      : gridColor,
                            1.0, emphasize ? Qt::SolidLine : Qt::DotLine));
        painter.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
    }

    // Build sorted draw order: wider/weaker first, narrower/stronger next, hovered & selected on
    // top so hit-testing in reverse order prefers smaller/focused overlapping envelopes.
    std::vector<const TrackedAccessPoint*> entries = collectPlottedEntries();
    std::sort(entries.begin(), entries.end(),
              [this](const TrackedAccessPoint* a, const TrackedAccessPoint* b) {
                  const int rankA = (a->ap.bssid == m_selectedBssid)
                                        ? 2
                                        : ((a->ap.bssid == m_hoveredBssid) ? 1 : 0);
                  const int rankB = (b->ap.bssid == m_selectedBssid)
                                        ? 2
                                        : ((b->ap.bssid == m_hoveredBssid) ? 1 : 0);
                  if (rankA != rankB) {
                      return rankA < rankB;
                  }
                  const int widthA = channelWidthMHz(a->ap.channelWidth);
                  const int widthB = channelWidthMHz(b->ap.channelWidth);
                  if (widthA != widthB) {
                      return widthA > widthB;
                  }
                  return a->ap.signalDbm < b->ap.signalDbm;
              });

    m_renderedCurves.clear();
    m_renderedCurves.reserve(entries.size());
    const bool hasFocusSelection = !m_selectedBssid.isEmpty();

    const TrackedAccessPoint* hoveredTracked = nullptr;

    for (const TrackedAccessPoint* tracked : entries) {
        const AccessPoint& ap = tracked->ap;
        const bool isSelected = (ap.bssid == m_selectedBssid);
        const bool isHovered = (ap.bssid == m_hoveredBssid);
        if (isHovered) {
            hoveredTracked = tracked;
        }

        const FrequencyRange prim = ap.primaryFrequencyRange();
        if (!prim.isValid()) {
            continue;
        }

        QColor stroke = tracked->color;
        QColor fillTop = tracked->color;
        QColor fillBottom = tracked->color;

        if (isSelected) {
            stroke = stroke.lighter(dark ? 118 : 95);
            fillTop.setAlpha(95);
            fillBottom.setAlpha(20);
        } else if (isHovered) {
            fillTop.setAlpha(85);
            fillBottom.setAlpha(18);
        } else if (hasFocusSelection) {
            stroke.setAlpha(105);
            fillTop.setAlpha(28);
            fillBottom.setAlpha(4);
        } else if (tracked->stale) {
            stroke.setAlpha(110);
            fillTop.setAlpha(24);
            fillBottom.setAlpha(5);
        } else {
            fillTop.setAlpha(56);
            fillBottom.setAlpha(10);
        }

        const double clampedDbm = std::clamp(ap.signalDbm, kMinDbm + 2.0, kMaxDbm - 2.0);
        const double peakY = dbmToY(clampedDbm, plot);
        const double baseY = plot.bottom();
        const double penWidth = isSelected ? 2.6 : (isHovered ? 2.3 : 1.7);
        const Qt::PenStyle penStyle = tracked->stale ? Qt::DashLine : Qt::SolidLine;

        auto drawSpan = [&](const FrequencyRange& span, bool recordPrimary) {
            const double lowX = freqToX(static_cast<double>(span.lowMHz), plot);
            const double highX = freqToX(static_cast<double>(span.highMHz), plot);
            if (highX < plot.left() || lowX > plot.right()) {
                return;
            }
            const QPainterPath fillPath = buildSpectrumMaskPath(lowX, highX, peakY, baseY, true);
            const QPainterPath strokePath = buildSpectrumMaskPath(lowX, highX, peakY, baseY, false);

            QLinearGradient grad(0.0, peakY, 0.0, baseY);
            grad.setColorAt(0.0, fillTop);
            grad.setColorAt(1.0, fillBottom);
            painter.fillPath(fillPath, grad);
            painter.setPen(QPen(stroke, penWidth, penStyle, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPath(strokePath);

            m_renderedCurves.push_back(RenderedCurve{
                .bssid = ap.bssid,
                .fillPath = fillPath,
                .peakPos = QPointF((lowX + highX) / 2.0, peakY),
            });
            (void)recordPrimary;
        };

        drawSpan(prim, true);
        if (const auto sec = computeSecondarySpan(ap.centerFreq2MHz, ap.channelWidth);
            sec.has_value()) {
            drawSpan(*sec, false);
        }
    }

    // Collision-avoiding ESSID labels
    std::vector<const TrackedAccessPoint*> labelOrder = entries;
    std::reverse(labelOrder.begin(), labelOrder.end()); // selected/hovered/strongest first
    std::vector<QRectF> placedLabels;
    QFont labelFont = font();
    labelFont.setPointSizeF(8.0);
    const QFontMetrics labelMetrics(labelFont);

    for (const TrackedAccessPoint* tracked : labelOrder) {
        const AccessPoint& ap = tracked->ap;
        const bool isSelected = (ap.bssid == m_selectedBssid);
        const bool isHovered = (ap.bssid == m_hoveredBssid);
        const FrequencyRange prim = ap.primaryFrequencyRange();
        if (!prim.isValid()) {
            continue;
        }
        const double centerX = freqToX(static_cast<double>(prim.centerMHz), plot);
        if (centerX < plot.left() - 20.0 || centerX > plot.right() + 20.0) {
            continue;
        }

        const double clampedDbm = std::clamp(ap.signalDbm, kMinDbm + 2.0, kMaxDbm - 2.0);
        const double peakY = dbmToY(clampedDbm, plot);
        const QString text =
            ap.connected ? QStringLiteral("● %1").arg(ap.displaySsid()) : ap.displaySsid();
        QFont f = labelFont;
        f.setBold(isSelected || isHovered || ap.connected);
        painter.setFont(f);
        const QRectF textBounds = labelMetrics.boundingRect(text);
        const double pillW = std::min(160.0, textBounds.width() + 12.0);
        const double pillH = textBounds.height() + 4.0;

        bool placed = false;
        QRectF chosenRect;
        for (int slot = 0; slot < 4; ++slot) {
            const double offsetY = static_cast<double>(slot) * (pillH + 2.0);
            const double x = std::clamp(centerX - pillW / 2.0, plot.left() + 2.0,
                                        std::max(plot.left() + 2.0, plot.right() - pillW - 2.0));
            const double y = std::max(plot.top() + 2.0, peakY - pillH - 4.0 - offsetY);
            const QRectF candidate(x, y, pillW, pillH);
            if (!rectIntersectsAny(candidate, placedLabels) || isSelected || isHovered) {
                chosenRect = candidate;
                placed = true;
                break;
            }
        }
        if (!placed) {
            continue;
        }
        placedLabels.push_back(chosenRect);

        QColor pillBg = dark ? QColor(0x0D, 0x14, 0x22, 215) : QColor(0xFF, 0xFF, 0xFF, 225);
        QColor pillBorder = tracked->color;
        pillBorder.setAlpha((isSelected || isHovered) ? 235 : 130);
        painter.setPen(QPen(pillBorder, (isSelected || isHovered) ? 1.4 : 0.9));
        painter.setBrush(pillBg);
        painter.drawRoundedRect(chosenRect, 4.0, 4.0);

        QColor ink = isSelected || isHovered ? tracked->color.lighter(dark ? 120 : 95)
                                             : (hasFocusSelection ? mutedText : textColor);
        painter.setPen(ink);
        const QString elided =
            labelMetrics.elidedText(text, Qt::ElideRight, static_cast<int>(pillW - 8.0));
        painter.drawText(chosenRect, Qt::AlignCenter, elided);
    }

    // Empty state hint
    if (entries.empty()) {
        painter.setPen(mutedText);
        QFont emptyFont = font();
        emptyFont.setPointSizeF(9.5);
        painter.setFont(emptyFont);
        painter.drawText(
            plot, Qt::AlignCenter,
            tr("No plotted %1 access points match the current filters.").arg(bandToString(m_band)));
    }

    // Reset Zoom pill
    m_resetZoomRect = QRectF();
    if (isZoomed()) {
        const QString resetText = tr("Reset Zoom");
        QFont zFont = font();
        zFont.setPointSizeF(8.0);
        zFont.setBold(true);
        const QFontMetrics zMetrics(zFont);
        const double rw = zMetrics.horizontalAdvance(resetText) + 16.0;
        const double rh = 22.0;
        m_resetZoomRect = QRectF(plot.right() - rw - 8.0, plot.top() + 8.0, rw, rh);
        painter.setPen(QPen(axisColor, 1.0));
        painter.setBrush(dark ? QColor(0x1E, 0x29, 0x3B, 230) : QColor(0xF1, 0xF5, 0xF9, 235));
        painter.drawRoundedRect(m_resetZoomRect, 5.0, 5.0);
        painter.setFont(zFont);
        painter.setPen(textColor);
        painter.drawText(m_resetZoomRect, Qt::AlignCenter, resetText);
    }

    // Hover HUD tooltip
    if (hoveredTracked != nullptr) {
        drawHudTooltip(painter, plot, *hoveredTracked, dark);
    }

    painter.restore();

    // Plot border
    painter.setPen(QPen(axisColor, 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(plot);

    // Y-axis labels
    painter.setFont(axisFont);
    painter.setPen(textColor);
    for (int dbm = -100; dbm <= -20; dbm += 10) {
        const double y = dbmToY(static_cast<double>(dbm), plot);
        const QRectF lblRect(2.0, y - 8.0, kLeftMargin - 8.0, 16.0);
        painter.drawText(lblRect, Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1").arg(dbm));
    }

    // X-axis channel labels with dynamic spacing
    double lastLabelRight = -1e9;
    const QFontMetrics xMetrics(axisFont);
    for (int ch : channels) {
        const double freq = static_cast<double>(channelToFrequency(m_band, ch));
        const double x = freqToX(freq, plot);
        if (x < plot.left() || x > plot.right()) {
            continue;
        }
        const bool isPsc = (m_band == WifiBand::Band6GHz && is6GHzPscChannel(ch));
        if (isPsc) {
            painter.setPen(QPen(QColor(0x0D, 0x94, 0x88), 2.5));
            painter.drawLine(QPointF(x, plot.bottom() - 4.0), QPointF(x, plot.bottom() + 2.0));
        }

        const QString chStr = QString::number(ch);
        const double lw = xMetrics.horizontalAdvance(chStr) + 6.0;
        if (x - lw / 2.0 < lastLabelRight + 4.0) {
            continue;
        }
        painter.setPen(isPsc ? QColor(0x0D, 0x94, 0x88) : textColor);
        painter.drawText(QRectF(x - lw / 2.0, plot.bottom() + 4.0, lw, 16.0), Qt::AlignCenter,
                         chStr);
        lastLabelRight = x + lw / 2.0;
    }

    // Axis captions
    painter.setPen(mutedText);
    QString xCaption =
        tr("Channel (%1–%2 MHz)")
            .arg(QString::number(m_viewMinMHz, 'f', 0), QString::number(m_viewMaxMHz, 'f', 0));
    if (m_band == WifiBand::Band6GHz) {
        xCaption.append(tr("  ·  Teal ticks = PSC"));
    }
    painter.drawText(QRectF(plot.left(), plot.bottom() + 19.0, plot.width(), 16.0), Qt::AlignCenter,
                     xCaption);
    painter.drawText(QRectF(2.0, 4.0, kLeftMargin - 6.0, 18.0), Qt::AlignRight | Qt::AlignVCenter,
                     tr("dBm"));
}

void ChannelGraphWidget::drawHudTooltip(QPainter& painter, const QRectF& plot,
                                        const TrackedAccessPoint& tracked, bool dark) const {
    const AccessPoint& ap = tracked.ap;
    QStringList lines;
    lines.append(ap.displaySsid());
    lines.append(
        QStringLiteral("%1  ·  %2 dBm").arg(ap.bssid, QString::number(ap.signalDbm, 'f', 1)));
    lines.append(
        QStringLiteral("Ch %1  ·  %2  ·  %3")
            .arg(ap.formattedChannel(), wifiStandardToString(ap.standard), ap.security.summary()));
    if (!ap.vendor.isEmpty() && !ap.routerModel.isEmpty()) {
        lines.append(QStringLiteral("%1  ·  %2").arg(ap.vendor, ap.routerModel));
    } else if (!ap.vendor.isEmpty()) {
        lines.append(ap.vendor);
    } else if (!ap.routerModel.isEmpty()) {
        lines.append(tr("Model: %1").arg(ap.routerModel));
    }
    if (ap.bssLoad.present) {
        lines.append(tr("Load: %1%  ·  Stations: %2")
                         .arg(QString::number(ap.bssLoad.channelUtilizationPercent(), 'f', 1))
                         .arg(ap.bssLoad.stationCount));
    }

    QFont tipFont = font();
    tipFont.setPointSizeF(8.0);
    const QFontMetrics fm(tipFont);
    double maxW = 0.0;
    for (const QString& line : lines) {
        maxW = std::max(maxW, static_cast<double>(fm.horizontalAdvance(line)));
    }
    const double lineH = static_cast<double>(fm.height()) + 2.0;
    const double boxW = maxW + 18.0;
    const double boxH = lineH * static_cast<double>(lines.size()) + 12.0;

    double tx = m_cursorPos.x() + 14.0;
    double ty = m_cursorPos.y() + 14.0;
    if (tx + boxW > plot.right() - 6.0) {
        tx = m_cursorPos.x() - boxW - 14.0;
    }
    if (ty + boxH > plot.bottom() - 6.0) {
        ty = m_cursorPos.y() - boxH - 14.0;
    }
    tx = std::clamp(tx, plot.left() + 6.0, std::max(plot.left() + 6.0, plot.right() - boxW - 6.0));
    ty = std::clamp(ty, plot.top() + 6.0, std::max(plot.top() + 6.0, plot.bottom() - boxH - 6.0));

    const QRectF box(tx, ty, boxW, boxH);
    painter.setPen(QPen(tracked.color, 1.3));
    painter.setBrush(dark ? QColor(0x0F, 0x17, 0x2A, 238) : QColor(0xFF, 0xFF, 0xFF, 242));
    painter.drawRoundedRect(box, 6.0, 6.0);

    painter.setFont(tipFont);
    for (int i = 0; i < lines.size(); ++i) {
        QFont f = tipFont;
        f.setBold(i == 0);
        painter.setFont(f);
        painter.setPen(i == 0 ? tracked.color.lighter(dark ? 120 : 95)
                              : (dark ? QColor(0xE2, 0xE8, 0xF0) : QColor(0x1E, 0x29, 0x3B)));
        painter.drawText(
            QRectF(tx + 9.0, ty + 6.0 + static_cast<double>(i) * lineH, maxW + 4.0, lineH),
            Qt::AlignLeft | Qt::AlignVCenter, lines[i]);
    }
}

void ChannelGraphWidget::wheelEvent(QWheelEvent* event) {
    const QRectF plot = plotRect();
    const double anchor = xToFreq(event->position().x(), plot);
    const double factor = (event->angleDelta().y() > 0) ? 0.82 : 1.22;
    zoomBy(factor, anchor);
    event->accept();
}

void ChannelGraphWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        if (isZoomed() && m_resetZoomRect.contains(event->position())) {
            resetZoom();
            event->accept();
            return;
        }
        m_dragging = true;
        m_dragMoved = false;
        m_dragStartX = event->position().x();
        m_dragStartMinMHz = m_viewMinMHz;
        m_dragStartMaxMHz = m_viewMaxMHz;
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ChannelGraphWidget::mouseMoveEvent(QMouseEvent* event) {
    m_cursorPos = event->position();
    if (m_dragging) {
        const double dx = event->position().x() - m_dragStartX;
        if (std::abs(dx) > 5.0) {
            m_dragMoved = true;
        }
        if (m_dragMoved && isZoomed()) {
            const QRectF plot = plotRect();
            const double span = m_dragStartMaxMHz - m_dragStartMinMHz;
            const double freqDelta = (dx / std::max(1.0, plot.width())) * span;
            m_viewMinMHz = m_dragStartMinMHz - freqDelta;
            m_viewMaxMHz = m_dragStartMaxMHz - freqDelta;
            clampView();
            setCursor(Qt::ClosedHandCursor);
            update();
        }
        event->accept();
        return;
    }

    if (isZoomed() && m_resetZoomRect.contains(event->position())) {
        setCursor(Qt::PointingHandCursor);
        if (!m_hoveredBssid.isEmpty()) {
            m_hoveredBssid.clear();
            update();
        }
        return;
    }

    const QString hit = bssidAtPoint(event->position());
    setCursor(hit.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
    if (hit != m_hoveredBssid || !hit.isEmpty()) {
        m_hoveredBssid = hit;
        update();
    }
}

void ChannelGraphWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && m_dragging) {
        const bool wasDrag = m_dragMoved;
        m_dragging = false;
        m_dragMoved = false;
        setCursor(Qt::ArrowCursor);
        if (!wasDrag) {
            const QString hit = bssidAtPoint(event->position());
            if (!hit.isEmpty()) {
                m_selectedBssid = hit;
                emit accessPointClicked(hit);
            } else {
                m_selectedBssid.clear();
                emit selectionCleared();
            }
            update();
        }
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void ChannelGraphWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const QString hit = bssidAtPoint(event->position());
        if (!hit.isEmpty()) {
            m_selectedBssid = hit;
            emit accessPointClicked(hit);
            emit accessPointDoubleClicked(hit);
            update();
        } else if (isZoomed()) {
            resetZoom();
        }
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void ChannelGraphWidget::leaveEvent(QEvent* event) {
    QWidget::leaveEvent(event);
    if (!m_hoveredBssid.isEmpty()) {
        m_hoveredBssid.clear();
        update();
    }
}

} // namespace linssid_ng
