// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/charts/TimeGraphWidget.hpp"

#include "ui/ApColorPalette.hpp"
#include "ui/ApFilterProxyModel.hpp"
#include "ui/ApTableModel.hpp"

#include <QComboBox>
#include <QDateTime>
#include <QFont>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

namespace linssid_ng {

namespace {

inline constexpr double kMinDbm = -100.0;
inline constexpr double kMaxDbm = -20.0;
inline constexpr qint64 kGapBreakMs = 20000;
inline constexpr double kLeftMargin = 54.0;
inline constexpr double kTopMargin = 20.0;
inline constexpr double kBottomMargin = 30.0;
inline constexpr double kRightLabelGutter = 140.0;
inline constexpr double kRightMinimalMargin = 18.0;

double pointToSegmentDistance(const QPointF& p, const QPointF& a, const QPointF& b) noexcept {
    const double dx = b.x() - a.x();
    const double dy = b.y() - a.y();
    const double lenSq = dx * dx + dy * dy;
    if (lenSq <= 1e-6) {
        return std::hypot(p.x() - a.x(), p.y() - a.y());
    }
    const double t = std::clamp(((p.x() - a.x()) * dx + (p.y() - a.y()) * dy) / lenSq, 0.0, 1.0);
    const double projX = a.x() + t * dx;
    const double projY = a.y() + t * dy;
    return std::hypot(p.x() - projX, p.y() - projY);
}

QString formatRelativeTime(qint64 deltaMs) {
    if (deltaMs <= 500) {
        return QStringLiteral("Now");
    }
    const qint64 secs = deltaMs / 1000;
    if (secs < 120) {
        return QStringLiteral("-%1s").arg(secs);
    }
    const qint64 mins = secs / 60;
    const qint64 rem = secs % 60;
    if (rem == 0) {
        return QStringLiteral("-%1m").arg(mins);
    }
    return QStringLiteral("-%1m%2s").arg(mins).arg(rem);
}

} // namespace

class TimePlotCanvas : public QWidget {
  public:
    explicit TimePlotCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMouseTracking(true);
        setMinimumHeight(180);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setModels(const ApTableModel* model, const ApFilterProxyModel* proxy) {
        m_model = model;
        m_proxy = proxy;
        update();
    }

    void setSelectedBssid(const QString& bssid) {
        if (m_selectedBssid == bssid) {
            return;
        }
        m_selectedBssid = bssid;
        update();
    }

    [[nodiscard]] QString selectedBssid() const {
        return m_selectedBssid;
    }

    void setTimeWindowSeconds(int seconds) {
        m_windowSeconds = std::max(30, seconds);
        update();
    }

    [[nodiscard]] int timeWindowSeconds() const noexcept {
        return m_windowSeconds;
    }

    void setShowLabels(bool show) {
        m_showLabels = show;
        update();
    }

    [[nodiscard]] bool showLabels() const noexcept {
        return m_showLabels;
    }

    [[nodiscard]] int plottedCount() const {
        return static_cast<int>(collectPlottedEntries().size());
    }

    std::function<void(const QString&)> onClicked;
    std::function<void(const QString&)> onDoubleClicked;
    std::function<void()> onCleared;

  protected:
    void paintEvent(QPaintEvent* /*event*/) override {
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

        const double rightMargin = m_showLabels ? kRightLabelGutter : kRightMinimalMargin;
        const QRectF plot(
            kLeftMargin, kTopMargin,
            std::max(80.0, static_cast<double>(width()) - kLeftMargin - rightMargin),
            std::max(60.0, static_cast<double>(height()) - kTopMargin - kBottomMargin));
        painter.fillRect(plot, canvasBg);

        const std::vector<const TrackedAccessPoint*> entries = collectPlottedEntries();
        const qint64 windowMs = static_cast<qint64>(m_windowSeconds) * 1000LL;
        qint64 endMs = 0;
        for (const TrackedAccessPoint* tracked : entries) {
            if (!tracked->history.empty()) {
                endMs = std::max(endMs, tracked->history.back().timestampMs);
            }
        }
        if (endMs <= 0) {
            endMs = QDateTime::currentMSecsSinceEpoch();
        }
        const qint64 startMs = endMs - windowMs;
        m_lastEndMs = endMs;
        m_lastStartMs = startMs;

        auto timeToX = [&](qint64 tsMs) -> double {
            const double ratio = static_cast<double>(tsMs - startMs) /
                                 static_cast<double>(std::max<qint64>(1, windowMs));
            return plot.left() + ratio * plot.width();
        };
        auto dbmToY = [&](double dbm) -> double {
            const double clamped = std::clamp(dbm, kMinDbm, kMaxDbm);
            const double ratio = (clamped - kMinDbm) / (kMaxDbm - kMinDbm);
            return plot.bottom() - ratio * plot.height();
        };

        // Gridlines
        for (int dbm = -90; dbm <= -20; dbm += 10) {
            const double y = dbmToY(static_cast<double>(dbm));
            painter.setPen(QPen(gridColor, 1.0, (dbm % 20 == 0) ? Qt::SolidLine : Qt::DotLine));
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        }

        constexpr int kVerticalTicks = 5;
        for (int i = 0; i <= kVerticalTicks; ++i) {
            const double x =
                plot.left() +
                (static_cast<double>(i) / static_cast<double>(kVerticalTicks)) * plot.width();
            painter.setPen(QPen(gridColor, 1.0, Qt::DotLine));
            painter.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
        }

        // Draw series & collect hit-test segments + right-gutter labels
        m_renderedSeries.clear();
        std::vector<LabelAnchor> labelAnchors;
        const bool hasSelection = !m_selectedBssid.isEmpty();

        std::vector<const TrackedAccessPoint*> drawOrder = entries;
        std::sort(drawOrder.begin(), drawOrder.end(),
                  [this](const TrackedAccessPoint* a, const TrackedAccessPoint* b) {
                      const int ra = (a->ap.bssid == m_selectedBssid)
                                         ? 2
                                         : ((a->ap.bssid == m_hoveredBssid) ? 1 : 0);
                      const int rb = (b->ap.bssid == m_selectedBssid)
                                         ? 2
                                         : ((b->ap.bssid == m_hoveredBssid) ? 1 : 0);
                      return ra < rb;
                  });

        const TrackedAccessPoint* hoveredTracked = nullptr;
        double hoveredSampleDbm = -100.0;
        qint64 hoveredSampleTs = endMs;

        painter.save();
        painter.setClipRect(plot);

        for (const TrackedAccessPoint* tracked : drawOrder) {
            const bool isSelected = (tracked->ap.bssid == m_selectedBssid);
            const bool isHovered = (tracked->ap.bssid == m_hoveredBssid);

            QColor color = tracked->color;
            if (!isSelected && !isHovered && hasSelection) {
                color.setAlpha(75);
            } else if (tracked->stale && !isSelected && !isHovered) {
                color.setAlpha(115);
            }

            const double lineWidth = isSelected ? 2.6 : (isHovered ? 2.3 : 1.7);
            painter.setPen(QPen(color, lineWidth, tracked->stale ? Qt::DashLine : Qt::SolidLine,
                                Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(color);

            std::vector<QPointF> visiblePts;
            QPainterPath path;
            qint64 prevTs = -1;
            QPointF lastPt;
            bool hasLastPt = false;
            double lastDbm = tracked->ap.signalDbm;
            double bestCursorDist = std::numeric_limits<double>::max();
            double bestCursorDbm = lastDbm;
            qint64 bestCursorTs = endMs;

            for (const SignalSample& sample : tracked->history) {
                if (sample.timestampMs < startMs - kGapBreakMs) {
                    continue;
                }
                const QPointF pt(timeToX(sample.timestampMs), dbmToY(sample.signalDbm));
                if (prevTs < 0 || (sample.timestampMs - prevTs) > kGapBreakMs) {
                    path.moveTo(pt);
                } else {
                    path.lineTo(pt);
                }
                prevTs = sample.timestampMs;
                visiblePts.push_back(pt);
                lastPt = pt;
                lastDbm = sample.signalDbm;
                hasLastPt = true;

                if (isHovered && m_hasCursor) {
                    const double dist = std::abs(pt.x() - m_cursorPos.x());
                    if (dist < bestCursorDist) {
                        bestCursorDist = dist;
                        bestCursorDbm = sample.signalDbm;
                        bestCursorTs = sample.timestampMs;
                    }
                }
            }

            if (!hasLastPt) {
                continue;
            }
            if (isHovered) {
                hoveredTracked = tracked;
                hoveredSampleDbm = bestCursorDbm;
                hoveredSampleTs = bestCursorTs;
            }

            painter.drawPath(path);
            if (visiblePts.size() == 1 || isSelected || isHovered) {
                const double dotRadius = isSelected || isHovered ? 3.2 : 2.6;
                for (const QPointF& pt : visiblePts) {
                    painter.drawEllipse(pt, dotRadius, dotRadius);
                }
            }

            m_renderedSeries.push_back(RenderedSeries{
                .bssid = tracked->ap.bssid,
                .points = std::move(visiblePts),
            });

            labelAnchors.push_back(LabelAnchor{
                .bssid = tracked->ap.bssid,
                .text = tracked->ap.connected
                            ? QStringLiteral("● %1").arg(tracked->ap.displaySsid())
                            : tracked->ap.displaySsid(),
                .color = tracked->color,
                .targetY = lastPt.y(),
                .anchorX = lastPt.x(),
                .emphasized = isSelected || isHovered,
                .dimmed = hasSelection && !isSelected && !isHovered,
            });
        }

        // Empty state
        if (labelAnchors.empty()) {
            painter.setPen(mutedText);
            QFont emptyFont = font();
            emptyFont.setPointSizeF(9.5);
            painter.setFont(emptyFont);
            painter.drawText(plot, Qt::AlignCenter,
                             tr("No signal history yet. Start scanning or open a replay session."));
        }

        // Hover crosshair
        if (m_hasCursor && plot.contains(m_cursorPos)) {
            painter.setPen(
                QPen(dark ? QColor(0x94, 0xA3, 0xB8, 120) : QColor(0x47, 0x55, 0x69, 110), 1.0,
                     Qt::DashLine));
            painter.drawLine(QPointF(m_cursorPos.x(), plot.top()),
                             QPointF(m_cursorPos.x(), plot.bottom()));
        }

        // Hover tooltip
        if (hoveredTracked != nullptr && m_hasCursor) {
            drawHoverTooltip(painter, plot, *hoveredTracked, hoveredSampleDbm, hoveredSampleTs,
                             endMs, dark);
        }

        painter.restore();

        // Border
        painter.setPen(QPen(axisColor, 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(plot);

        // Y-axis labels
        QFont axisFont = font();
        axisFont.setPointSizeF(8.0);
        painter.setFont(axisFont);
        painter.setPen(textColor);
        for (int dbm = -100; dbm <= -20; dbm += 10) {
            const double y = dbmToY(static_cast<double>(dbm));
            painter.drawText(QRectF(2.0, y - 8.0, kLeftMargin - 8.0, 16.0),
                             Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("%1").arg(dbm));
        }
        painter.setPen(mutedText);
        painter.drawText(QRectF(2.0, 2.0, kLeftMargin - 6.0, 16.0),
                         Qt::AlignRight | Qt::AlignVCenter, tr("dBm"));

        // X-axis relative time labels
        painter.setPen(textColor);
        for (int i = 0; i <= kVerticalTicks; ++i) {
            const double frac = static_cast<double>(i) / static_cast<double>(kVerticalTicks);
            const double x = plot.left() + frac * plot.width();
            const qint64 ts = startMs + static_cast<qint64>(frac * static_cast<double>(windowMs));
            const QString label = formatRelativeTime(endMs - ts);
            painter.drawText(QRectF(x - 28.0, plot.bottom() + 5.0, 56.0, 18.0), Qt::AlignCenter,
                             label);
        }

        // Right-gutter aligned ESSID labels with collision spacing
        if (m_showLabels && !labelAnchors.empty()) {
            std::sort(
                labelAnchors.begin(), labelAnchors.end(),
                [](const LabelAnchor& a, const LabelAnchor& b) { return a.targetY < b.targetY; });
            const QFontMetrics fm(axisFont);
            const double rowH = std::max(14.0, static_cast<double>(fm.height()) + 2.0);
            std::vector<double> placedY(labelAnchors.size(), 0.0);
            for (std::size_t i = 0; i < labelAnchors.size(); ++i) {
                double y = std::clamp(labelAnchors[i].targetY, plot.top() + rowH / 2.0,
                                      plot.bottom() - rowH / 2.0);
                if (i > 0 && y < placedY[i - 1] + rowH) {
                    y = placedY[i - 1] + rowH;
                }
                placedY[i] = y;
            }
            for (std::size_t i = labelAnchors.size(); i-- > 0;) {
                const double maxY = plot.bottom() - rowH / 2.0;
                if (placedY[i] > maxY) {
                    placedY[i] = maxY;
                }
                if (i > 0 && placedY[i - 1] > placedY[i] - rowH) {
                    placedY[i - 1] = std::max(plot.top() + rowH / 2.0, placedY[i] - rowH);
                }
            }

            const double availW = kRightLabelGutter - 14.0;
            for (std::size_t i = 0; i < labelAnchors.size(); ++i) {
                const LabelAnchor& lbl = labelAnchors[i];
                const double y = placedY[i];
                QColor lineColor = lbl.color;
                if (lbl.dimmed) {
                    lineColor.setAlpha(80);
                }
                painter.setPen(QPen(lineColor, lbl.emphasized ? 1.8 : 1.0));
                painter.drawLine(QPointF(plot.right() + 1.0, lbl.targetY),
                                 QPointF(plot.right() + 8.0, y));

                QFont f = axisFont;
                f.setBold(lbl.emphasized);
                painter.setFont(f);
                painter.setPen(lbl.dimmed ? mutedText : lineColor.lighter(dark ? 115 : 95));
                const QString elided =
                    fm.elidedText(lbl.text, Qt::ElideRight, static_cast<int>(availW));
                painter.drawText(QRectF(plot.right() + 11.0, y - rowH / 2.0, availW, rowH),
                                 Qt::AlignLeft | Qt::AlignVCenter, elided);
            }
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        m_cursorPos = event->position();
        m_hasCursor = true;
        const QString hit = bssidNearPoint(m_cursorPos, 12.0);
        setCursor(hit.isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
        m_hoveredBssid = hit;
        update();
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            const QString hit = bssidNearPoint(event->position(), 12.0);
            if (!hit.isEmpty()) {
                m_selectedBssid = hit;
                if (onClicked) {
                    onClicked(hit);
                }
            } else {
                m_selectedBssid.clear();
                if (onCleared) {
                    onCleared();
                }
            }
            update();
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            const QString hit = bssidNearPoint(event->position(), 12.0);
            if (!hit.isEmpty()) {
                m_selectedBssid = hit;
                if (onClicked) {
                    onClicked(hit);
                }
                if (onDoubleClicked) {
                    onDoubleClicked(hit);
                }
                update();
            }
            event->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        QWidget::leaveEvent(event);
        m_hasCursor = false;
        m_hoveredBssid.clear();
        update();
    }

  private:
    struct RenderedSeries {
        QString bssid;
        std::vector<QPointF> points;
    };

    struct LabelAnchor {
        QString bssid;
        QString text;
        QColor color;
        double targetY = 0.0;
        double anchorX = 0.0;
        bool emphasized = false;
        bool dimmed = false;
    };

    [[nodiscard]] std::vector<const TrackedAccessPoint*> collectPlottedEntries() const {
        std::vector<const TrackedAccessPoint*> result;
        if (m_model == nullptr || m_proxy == nullptr) {
            return result;
        }
        const int rows = m_proxy->rowCount();
        for (int row = 0; row < rows; ++row) {
            const QModelIndex sourceIdx = m_proxy->mapToSource(m_proxy->index(row, 0));
            const TrackedAccessPoint* tracked = m_model->entryAt(sourceIdx.row());
            if (tracked == nullptr || !tracked->plotEnabled) {
                continue;
            }
            result.push_back(tracked);
        }
        return result;
    }

    [[nodiscard]] QString bssidNearPoint(const QPointF& pos, double maxDist) const {
        QString bestBssid;
        double bestDist = maxDist;
        for (auto it = m_renderedSeries.crbegin(); it != m_renderedSeries.crend(); ++it) {
            const auto& pts = it->points;
            if (pts.size() == 1) {
                const double d = std::hypot(pos.x() - pts[0].x(), pos.y() - pts[0].y());
                if (d <= bestDist) {
                    bestDist = d;
                    bestBssid = it->bssid;
                }
                continue;
            }
            for (std::size_t i = 1; i < pts.size(); ++i) {
                const double d = pointToSegmentDistance(pos, pts[i - 1], pts[i]);
                if (d <= bestDist) {
                    bestDist = d;
                    bestBssid = it->bssid;
                }
            }
        }
        return bestBssid;
    }

    void drawHoverTooltip(QPainter& painter, const QRectF& plot, const TrackedAccessPoint& tracked,
                          double sampleDbm, qint64 sampleTs, qint64 endMs, bool dark) const {
        const QStringList lines = {
            tracked.ap.displaySsid(),
            QStringLiteral("%1 dBm  ·  %2")
                .arg(QString::number(sampleDbm, 'f', 1), formatRelativeTime(endMs - sampleTs)),
            QStringLiteral("%1  ·  Ch %2  ·  %3")
                .arg(bandToString(tracked.ap.band), tracked.ap.formattedChannel(),
                     tracked.ap.security.summary()),
        };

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
        tx = std::clamp(tx, plot.left() + 6.0,
                        std::max(plot.left() + 6.0, plot.right() - boxW - 6.0));
        ty = std::clamp(ty, plot.top() + 6.0,
                        std::max(plot.top() + 6.0, plot.bottom() - boxH - 6.0));

        const QRectF box(tx, ty, boxW, boxH);
        painter.setPen(QPen(tracked.color, 1.3));
        painter.setBrush(dark ? QColor(0x0F, 0x17, 0x2A, 238) : QColor(0xFF, 0xFF, 0xFF, 242));
        painter.drawRoundedRect(box, 6.0, 6.0);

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

    const ApTableModel* m_model = nullptr;
    const ApFilterProxyModel* m_proxy = nullptr;
    QString m_selectedBssid;
    QString m_hoveredBssid;
    QPointF m_cursorPos;
    bool m_hasCursor = false;
    int m_windowSeconds = 300;
    bool m_showLabels = true;
    qint64 m_lastStartMs = 0;
    qint64 m_lastEndMs = 0;
    std::vector<RenderedSeries> m_renderedSeries;
};

TimeGraphWidget::TimeGraphWidget(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* bar = new QHBoxLayout();
    bar->setContentsMargins(8, 4, 8, 4);
    bar->setSpacing(6);

    bar->addWidget(new QLabel(tr("Window:"), this));
    m_windowCombo = new QComboBox(this);
    m_windowCombo->addItem(tr("2 min"), 120);
    m_windowCombo->addItem(tr("5 min"), 300);
    m_windowCombo->addItem(tr("15 min"), 900);
    m_windowCombo->setCurrentIndex(1);
    bar->addWidget(m_windowCombo);

    m_labelsBtn = new QToolButton(this);
    m_labelsBtn->setText(tr("Show Labels"));
    m_labelsBtn->setCheckable(true);
    m_labelsBtn->setChecked(true);
    bar->addWidget(m_labelsBtn);

    bar->addStretch(1);
    auto* hint = new QLabel(tr("Click a curve to highlight & inspect"), this);
    QFont hf = hint->font();
    hf.setPointSizeF(8.0);
    hint->setFont(hf);
    bar->addWidget(hint);

    layout->addLayout(bar);

    m_canvas = new TimePlotCanvas(this);
    m_canvas->onClicked = [this](const QString& bssid) { emit accessPointClicked(bssid); };
    m_canvas->onDoubleClicked = [this](const QString& bssid) {
        emit accessPointDoubleClicked(bssid);
    };
    m_canvas->onCleared = [this]() { emit selectionCleared(); };
    layout->addWidget(m_canvas, 1);

    connect(m_windowCombo, &QComboBox::currentIndexChanged, this,
            [this]() { m_canvas->setTimeWindowSeconds(m_windowCombo->currentData().toInt()); });
    connect(m_labelsBtn, &QToolButton::toggled, this,
            [this](bool checked) { m_canvas->setShowLabels(checked); });
}

void TimeGraphWidget::setModels(const ApTableModel* model, const ApFilterProxyModel* proxy) {
    m_canvas->setModels(model, proxy);
}

void TimeGraphWidget::setSelectedBssid(const QString& bssid) {
    m_canvas->setSelectedBssid(bssid);
}

QString TimeGraphWidget::selectedBssid() const {
    return m_canvas->selectedBssid();
}

void TimeGraphWidget::setTimeWindowSeconds(int seconds) {
    const int idx = m_windowCombo->findData(seconds);
    if (idx >= 0) {
        const QSignalBlocker blocker(m_windowCombo);
        m_windowCombo->setCurrentIndex(idx);
    }
    m_canvas->setTimeWindowSeconds(seconds);
}

int TimeGraphWidget::timeWindowSeconds() const noexcept {
    return m_canvas->timeWindowSeconds();
}

void TimeGraphWidget::setShowLabels(bool show) {
    const QSignalBlocker blocker(m_labelsBtn);
    m_labelsBtn->setChecked(show);
    m_canvas->setShowLabels(show);
}

bool TimeGraphWidget::showLabels() const noexcept {
    return m_canvas->showLabels();
}

int TimeGraphWidget::plottedCount() const {
    return m_canvas->plottedCount();
}

void TimeGraphWidget::refresh() {
    m_canvas->update();
}

} // namespace linssid_ng
