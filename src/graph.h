#pragma once

#include <QColor>
#include <QPointer>
#include <QQuickItem>

#include "series.h"

// A live line graph drawn straight into the scene graph: a soft line with a fading fill
// under it and a dot on the newest value. It only redraws when its series get a new
// sample, so an idle graph costs nothing.
//
// With `mirrored`, the middle of the graph is zero: `series` grows up from it and
// `series2` grows down (download/upload, read/write).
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
    // How many of the newest samples to show (the series may hold more).
    Q_PROPERTY(int span READ span WRITE setSpan NOTIFY styleChanged)
    // Scale between the lowest and highest visible values instead of from zero
    // (for sparklines of temperatures and the like); minScale is then the smallest span.
    Q_PROPERTY(bool fitRange READ fitRange WRITE setFitRange NOTIFY styleChanged)
    // With `mirrored`, the space in px between the upper and lower halves' zero lines
    Q_PROPERTY(qreal mirrorGap READ mirrorGap WRITE setMirrorGap NOTIFY styleChanged)
    // The top of the scale actually in use, for labelling it.
    Q_PROPERTY(qreal scaleMax READ scaleMax NOTIFY scaleMaxChanged)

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
    bool binaryScale() const { return m_binaryScale; }
    int span() const { return m_span; }
    bool fitRange() const { return m_fit; }
    qreal mirrorGap() const { return m_mirrorGap; }
    void setMirrorGap(qreal g);
    void setFitRange(bool f);
    void setSpan(int s);
    void setBinaryScale(bool b);

signals:
    void seriesChanged();
    void styleChanged();
    void scaleMaxChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void watch(Series *s);
    void recomputeScale();

    QPointer<Series> m_series;
    QPointer<Series> m_series2;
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
    qreal m_mirrorGap = 8;
    qreal m_scaleMin = 0;
};
