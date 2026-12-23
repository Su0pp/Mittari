#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickItem>
#include <QVariantMap>
#include <vector>

#include "series.h"

// A live line graph drawn straight into the scene graph: a soft line with a fading fill
// under it and a dot on the newest value. It only redraws when its series get a new
// sample, so an idle graph costs nothing.
//
// With `mirrored`, the middle of the graph is zero: `series` grows up from it and
// `series2` grows down (download/upload, read/write).
//
// Normally it shows the newest `span` samples. zoomTo() freezes it on a stretch of time
// instead, until resetZoom() (or until that stretch has dropped out of the history).
class Graph : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Series *series READ series WRITE setSeries NOTIFY seriesChanged)
    Q_PROPERTY(Series *series2 READ series2 WRITE setSeries2 NOTIFY seriesChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
    Q_PROPERTY(QColor color2 READ color2 WRITE setColor2 NOTIFY styleChanged)
    Q_PROPERTY(bool mirrored READ mirrored WRITE setMirrored NOTIFY styleChanged)
    Q_PROPERTY(qreal lineWidth READ lineWidth WRITE setLineWidth NOTIFY styleChanged)
    Q_PROPERTY(qreal fillOpacity READ fillOpacity WRITE setFillOpacity NOTIFY styleChanged)
    // Fixed top of the scale (100 for percentages); 0 scales to the data.
    Q_PROPERTY(qreal maxValue READ maxValue WRITE setMaxValue NOTIFY styleChanged)
    // When scaling to the data, the scale never drops below this.
    Q_PROPERTY(qreal minScale READ minScale WRITE setMinScale NOTIFY styleChanged)
    // Round the scale in steps of 1024 (for bytes) instead of 10.
    Q_PROPERTY(bool binaryScale READ binaryScale WRITE setBinaryScale NOTIFY styleChanged)
    // How many of the newest samples to show (the series may hold more). Negative: that many
    // minutes of the long-term history instead (Series::longTerm), with gaps where nothing
    // was recorded.
    Q_PROPERTY(int span READ span WRITE setSpan NOTIFY styleChanged)
    // Scale between the lowest and highest visible values instead of from zero
    // (for sparklines of temperatures and the like); minScale is then the smallest span.
    Q_PROPERTY(bool fitRange READ fitRange WRITE setFitRange NOTIFY styleChanged)
    // Draw across gaps instead of leaving them open
    Q_PROPERTY(bool joinGaps READ joinGaps WRITE setJoinGaps NOTIFY styleChanged)
    // With `mirrored`, the space in px between the upper and lower halves' zero lines
    Q_PROPERTY(qreal mirrorGap READ mirrorGap WRITE setMirrorGap NOTIFY styleChanged)
    // The top of the scale actually in use, for labelling it.
    Q_PROPERTY(qreal scaleMax READ scaleMax NOTIFY scaleMaxChanged)
    // and its bottom, which is only not zero with fitRange
    Q_PROPERTY(qreal scaleMin READ scaleMin NOTIFY scaleMaxChanged)
    // Zoomed in on a stretch, and its first and last moment (ms since the epoch)
    Q_PROPERTY(bool zoomed READ zoomed NOTIFY zoomChanged)
    Q_PROPERTY(double zoomFrom READ zoomFrom NOTIFY zoomChanged)
    Q_PROPERTY(double zoomTill READ zoomTill NOTIFY zoomChanged)

public:
    explicit Graph(QQuickItem *parent = nullptr);

    Series *series() const { return m_series; }
    void setSeries(Series *s);
    Series *series2() const { return m_series2; }
    void setSeries2(Series *s);
    QColor color() const { return m_color; }
    void setColor(const QColor &c);
    QColor color2() const { return m_color2; }
    void setColor2(const QColor &c);
    bool mirrored() const { return m_mirrored; }
    void setMirrored(bool m);
    qreal lineWidth() const { return m_lineWidth; }
    void setLineWidth(qreal w);
    qreal fillOpacity() const { return m_fillOpacity; }
    void setFillOpacity(qreal o);
    qreal maxValue() const { return m_maxValue; }
    void setMaxValue(qreal v);
    qreal minScale() const { return m_minScale; }
    void setMinScale(qreal v);
    qreal scaleMax() const { return m_scaleMax; }
    qreal scaleMin() const { return m_scaleMin; }
    bool binaryScale() const { return m_binaryScale; }
    int span() const { return m_span; }
    bool fitRange() const { return m_fit; }
    qreal mirrorGap() const { return m_mirrorGap; }
    void setMirrorGap(qreal g);
    void setFitRange(bool f);
    bool joinGaps() const { return m_joinGaps; }
    void setJoinGaps(bool j);
    void setSpan(int s);
    void setBinaryScale(bool b);
    bool zoomed() const { return m_zoomTill > 0; }
    double zoomFrom() const { return double(m_zoomFrom); }
    double zoomTill() const { return double(m_zoomTill); }

    // The drawn point nearest to x, or an empty map where there's no data:
    // {x, time, y, value} and, with series2, {y2, value2}. When several samples share a
    // pixel it's their peak, as drawn. `value` is NaN where nothing was recorded.
    Q_INVOKABLE QVariantMap pointAt(qreal x) const;
    // Zooms in on what's between two x positions. False when there are too few samples.
    Q_INVOKABLE bool zoomTo(qreal x1, qreal x2);
    Q_INVOKABLE void resetZoom();

signals:
    void zoomChanged();
    void viewUpdated(); // what's drawn has changed: new samples, another scale or range
    void seriesChanged();
    void styleChanged();
    void scaleMaxChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    // One drawn point: where it is, and the sample (the peak of its bucket) behind it
    struct Point { qreal x, y; double value; qint64 time; };

    void watch(Series *s);
    void rewatch();
    bool longView() const { return m_span < 0; }
    // What's drawn for a series: itself, or its long-term history
    Series *source(Series *s) const { return s && longView() ? s->longTerm() : s; }
    void recomputeScale();
    void refresh();
    // The samples in view, as a half-open index range
    void range(const Series *s, int &from, int &to) const;
    std::vector<Point> points(const Series *s, bool down, qreal *base = nullptr, qreal *dx = nullptr) const;
    int nearest(const std::vector<Point> &pts, qreal x) const;

    QPointer<Series> m_series;
    QPointer<Series> m_series2;
    QList<QPointer<Series>> m_watched;
    QColor m_color = QColor(0x7a, 0xa2, 0xf7);
    QColor m_color2 = QColor(0xbb, 0x9a, 0xf7);
    bool m_mirrored = false;
    qreal m_lineWidth = 2.5;
    qreal m_fillOpacity = 0.32;
    qreal m_maxValue = 0;
    qreal m_minScale = 1;
    qreal m_scaleMax = 1;
    bool m_stale = false; // got data while hidden
    bool m_binaryScale = false;
    int m_span = 120;
    bool m_fit = false;
    bool m_joinGaps = false;
    qreal m_mirrorGap = 8;
    qreal m_scaleMin = 0;
    qint64 m_zoomFrom = 0, m_zoomTill = 0; // 0 = live
    int m_zoomSlots = 0;                   // samples in the zoomed stretch when it was chosen
};
