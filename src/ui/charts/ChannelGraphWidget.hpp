// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/models/ChannelMath.hpp"

#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <vector>

namespace linssid_ng {

class ApFilterProxyModel;
class ApTableModel;
struct TrackedAccessPoint;

class ChannelGraphWidget : public QWidget {
    Q_OBJECT

  public:
    explicit ChannelGraphWidget(WifiBand band, QWidget* parent = nullptr);

    void setModels(const ApTableModel* model, const ApFilterProxyModel* proxy);
    void setSelectedBssid(const QString& bssid);
    [[nodiscard]] QString selectedBssid() const;
    [[nodiscard]] WifiBand band() const noexcept;
    [[nodiscard]] int plottedCount() const;

    void resetZoom();
    void zoomBy(double factor, double anchorFreqMHz);
    [[nodiscard]] double viewMinMHz() const noexcept;
    [[nodiscard]] double viewMaxMHz() const noexcept;

    [[nodiscard]] QString bssidAtPoint(const QPointF& pos) const;

  signals:
    void accessPointClicked(const QString& bssid);
    void accessPointDoubleClicked(const QString& bssid);
    void selectionCleared();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

  private:
    struct RenderedCurve {
        QString bssid;
        QPainterPath fillPath;
        QPointF peakPos;
    };

    [[nodiscard]] QRectF plotRect() const;
    [[nodiscard]] double freqToX(double freqMHz, const QRectF& plot) const noexcept;
    [[nodiscard]] double xToFreq(double x, const QRectF& plot) const noexcept;
    [[nodiscard]] double dbmToY(double dbm, const QRectF& plot) const noexcept;
    [[nodiscard]] bool isZoomed() const noexcept;
    [[nodiscard]] std::vector<const TrackedAccessPoint*> collectPlottedEntries() const;
    void clampView();
    void drawHudTooltip(QPainter& painter, const QRectF& plot, const TrackedAccessPoint& tracked,
                        bool dark) const;

    WifiBand m_band = WifiBand::Band24GHz;
    double m_fullMinMHz = 2398.0;
    double m_fullMaxMHz = 2498.0;
    double m_minSpanMHz = 40.0;
    double m_viewMinMHz = 2398.0;
    double m_viewMaxMHz = 2498.0;

    const ApTableModel* m_model = nullptr;
    const ApFilterProxyModel* m_proxy = nullptr;

    QString m_selectedBssid;
    QString m_hoveredBssid;
    QPointF m_cursorPos;

    bool m_dragging = false;
    bool m_dragMoved = false;
    double m_dragStartX = 0.0;
    double m_dragStartMinMHz = 0.0;
    double m_dragStartMaxMHz = 0.0;

    mutable QRectF m_resetZoomRect;
    mutable std::vector<RenderedCurve> m_renderedCurves;
};

} // namespace linssid_ng
