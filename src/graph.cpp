#include "graph.h"

#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <QtMath>
#include <algorithm>
#include <vector>

namespace {

using CP = QSGGeometry::ColoredPoint2D;

// Premultiplied colour with an extra alpha factor, as the vertex colour material wants.
void setPoint(CP &p, float x, float y, const QColor &c, float alpha)
{
    const float a = float(c.alphaF()) * std::clamp(alpha, 0.f, 1.f);
    p.set(x, y, uchar(c.red() * a), uchar(c.green() * a), uchar(c.blue() * a), uchar(255 * a));
}

QSGGeometryNode *makeNode(QSGGeometry *g)
{
    auto *node = new QSGGeometryNode;
    node->setGeometry(g);
    node->setMaterial(new QSGVertexColorMaterial);
    node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial | QSGNode::OwnedByParent);
    return node;
}

// Catmull-Rom through the samples, a few steps per gap, kept between `lo` and `hi`
// so the curve never swings past zero or the top.
std::vector<QPointF> smoothCurve(const std::vector<QPointF> &p, qreal lo, qreal hi)
{
    std::vector<QPointF> out;
    if (p.size() < 3)
        return p;
    constexpr int steps = 4;
    out.reserve(p.size() * steps);
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        const QPointF p0 = p[i ? i - 1 : 0], p1 = p[i], p2 = p[i + 1];
        const QPointF p3 = p[std::min(i + 2, p.size() - 1)];
        for (int s = 0; s < steps; ++s) {
            const qreal t = qreal(s) / steps, t2 = t * t, t3 = t2 * t;
            QPointF q = 0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2
                               + (-p0 + 3 * p1 - 3 * p2 + p3) * t3);
            q.setX(p1.x() + (p2.x() - p1.x()) * t); // x stays evenly spaced
            q.setY(std::clamp(q.y(), lo, hi));
            out.push_back(q);
        }
    }
    out.push_back(p.back());
    return out;
}

// The fading area between the curve and the baseline.
QSGGeometryNode *fillNode(const std::vector<QPointF> &pts, qreal base, qreal range,
                          const QColor &c, qreal opacity)
{
    auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), int(pts.size() * 2));
    g->setDrawingMode(QSGGeometry::DrawTriangleStrip);
    CP *v = g->vertexDataAsColoredPoint2D();
    for (size_t i = 0; i < pts.size(); ++i) {
        const qreal frac = range > 0 ? std::abs(base - pts[i].y()) / range : 0;
        setPoint(v[2 * i], float(pts[i].x()), float(pts[i].y()), c, float(opacity * (0.35 + 0.65 * frac)));
        setPoint(v[2 * i + 1], float(pts[i].x()), float(base), c, 0);
    }
    return makeNode(g);
}

// A line of the given width with a one-pixel soft edge on both sides, so it looks
// antialiased without multisampling the whole window.
QSGGeometryNode *lineNode(const std::vector<QPointF> &pts, qreal width, const QColor &c)
{
    const int n = int(pts.size());
    auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), n * 4, (n - 1) * 18,
                              QSGGeometry::UnsignedIntType);
    g->setDrawingMode(QSGGeometry::DrawTriangles);
    CP *v = g->vertexDataAsColoredPoint2D();
    const qreal hw = width / 2, feather = 1.0;
    for (int i = 0; i < n; ++i) {
        const QPointF a = pts[std::max(i - 1, 0)], b = pts[std::min(i + 1, n - 1)];
        QPointF t = b - a;
        const qreal len = std::hypot(t.x(), t.y());
        t = len > 0 ? t / len : QPointF(1, 0);
        const QPointF nrm(-t.y(), t.x());
        const QPointF p = pts[i];
        const QPointF o1 = p + nrm * (hw + feather), i1 = p + nrm * hw;
        const QPointF i2 = p - nrm * hw, o2 = p - nrm * (hw + feather);
        setPoint(v[4 * i + 0], float(o1.x()), float(o1.y()), c, 0);
        setPoint(v[4 * i + 1], float(i1.x()), float(i1.y()), c, 1);
        setPoint(v[4 * i + 2], float(i2.x()), float(i2.y()), c, 1);
        setPoint(v[4 * i + 3], float(o2.x()), float(o2.y()), c, 0);
    }
    quint32 *idx = g->indexDataAsUInt();
    int k = 0;
    for (int i = 0; i + 1 < n; ++i) {
        for (int band = 0; band < 3; ++band) {
            const quint32 a = 4 * i + band, b = a + 1, c2 = 4 * (i + 1) + band, d = c2 + 1;
            idx[k++] = a; idx[k++] = b; idx[k++] = c2;
            idx[k++] = b; idx[k++] = d; idx[k++] = c2;
        }
    }
    return makeNode(g);
}

// The dot on the newest sample.
QSGGeometryNode *dotNode(const QPointF &c0, qreal r, const QColor &c)
{
    constexpr int segs = 28;
    auto *g = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), 1 + segs * 2, segs * 9,
                              QSGGeometry::UnsignedIntType);
    g->setDrawingMode(QSGGeometry::DrawTriangles);
    CP *v = g->vertexDataAsColoredPoint2D();
    setPoint(v[0], float(c0.x()), float(c0.y()), c, 1);
    for (int s = 0; s < segs; ++s) {
        const qreal a = 2 * M_PI * s / segs;
        const QPointF d(std::cos(a), std::sin(a));
        const QPointF in = c0 + d * r, out = c0 + d * (r + 1);
        setPoint(v[1 + 2 * s], float(in.x()), float(in.y()), c, 1);
        setPoint(v[2 + 2 * s], float(out.x()), float(out.y()), c, 0);
    }
    quint32 *idx = g->indexDataAsUInt();
    int k = 0;
    for (int s = 0; s < segs; ++s) {
        const quint32 in = 1 + 2 * s, out = in + 1;
        const quint32 in2 = 1 + 2 * ((s + 1) % segs), out2 = in2 + 1;
        idx[k++] = 0; idx[k++] = in; idx[k++] = in2;
        idx[k++] = in; idx[k++] = out; idx[k++] = in2;
        idx[k++] = out; idx[k++] = out2; idx[k++] = in2;
    }
    return makeNode(g);
}

// Rounds a scale up to 1, 2 or 5 × 10^n, so the label reads cleanly.
qreal niceCeil(qreal v)
{
    if (v <= 0)
        return 1;
    const qreal mag = std::pow(10, std::floor(std::log10(v)));
    for (qreal m : { 1.0, 2.0, 2.5, 5.0, 10.0 }) {
        if (v <= m * mag)
            return m * mag;
    }
    return 10 * mag;
}

} // namespace

Graph::Graph(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

void Graph::watch(Series *s)
{
    if (s)
        connect(s, &Series::updated, this, [this] {
            // A hidden graph (another page) only redraws when it's shown again,
            // so it doesn't make the window draw extra frames.
            if (!isVisible()) {
                m_stale = true;
                return;
            }
            recomputeScale();
            update();
        });
}

void Graph::setSeries(Series *s)
{
    if (m_series == s)
        return;
    if (m_series)
        disconnect(m_series, nullptr, this, nullptr);
    m_series = s;
    watch(s);
    recomputeScale();
    update();
    emit seriesChanged();
}

void Graph::setSeries2(Series *s)
{
    if (m_series2 == s)
        return;
    if (m_series2)
        disconnect(m_series2, nullptr, this, nullptr);
    m_series2 = s;
    watch(s);
    recomputeScale();
    update();
    emit seriesChanged();
}

#define GRAPH_SETTER(fn, member, type)          \
    void Graph::fn(type v)                     \
    {                                          \
        if (member == v)                       \
            return;                            \
        member = v;                            \
        recomputeScale();                      \
        update();                              \
        emit styleChanged();                   \
    }
GRAPH_SETTER(setColor, m_color, const QColor &)
GRAPH_SETTER(setColor2, m_color2, const QColor &)
GRAPH_SETTER(setMirrored, m_mirrored, bool)
GRAPH_SETTER(setLineWidth, m_lineWidth, qreal)
GRAPH_SETTER(setFillOpacity, m_fillOpacity, qreal)
GRAPH_SETTER(setMaxValue, m_maxValue, qreal)
GRAPH_SETTER(setMinScale, m_minScale, qreal)
GRAPH_SETTER(setBinaryScale, m_binaryScale, bool)
GRAPH_SETTER(setFitRange, m_fit, bool)
GRAPH_SETTER(setMirrorGap, m_mirrorGap, qreal)

void Graph::setSpan(int s)
{
    s = std::max(2, s);
    if (s == m_span)
        return;
    m_span = s;
    recomputeScale();
    update();
    emit styleChanged();
}
#undef GRAPH_SETTER

void Graph::recomputeScale()
{
    if (m_fit) {
        qreal lo = 1e300, hi = -1e300;
        for (Series *s : { m_series.data(), m_series2.data() }) {
            if (!s)
                continue;
            const auto &v = s->values();
            const size_t from = v.size() > size_t(m_span) ? v.size() - size_t(m_span) : 0;
            for (size_t i = from; i < v.size(); ++i) {
                lo = std::min(lo, v[i]);
                hi = std::max(hi, v[i]);
            }
        }
        if (lo > hi) { lo = 0; hi = 1; }
        const qreal minSpan = std::max(m_minScale, 1e-9);
        if (hi - lo < minSpan) {
            const qreal mid = (hi + lo) / 2;
            lo = mid - minSpan / 2;
            hi = mid + minSpan / 2;
        }
        const qreal pad = (hi - lo) * 0.12;
        m_scaleMin = lo - pad;
        if (!qFuzzyCompare(hi + pad, m_scaleMax)) {
            m_scaleMax = hi + pad;
            emit scaleMaxChanged();
        }
        return;
    }
    m_scaleMin = 0;
    qreal s = m_maxValue;
    if (s <= 0) {
        qreal peak = 0;
        for (Series *s : { m_series.data(), m_series2.data() }) {
            if (!s)
                continue;
            const auto &v = s->values();
            const size_t from = v.size() > size_t(m_span) ? v.size() - size_t(m_span) : 0;
            for (size_t i = from; i < v.size(); ++i)
                peak = std::max(peak, v[i]);
        }
        s = std::max(peak * 1.1, m_minScale);
        if (m_binaryScale) {
            qreal unit = 1;
            while (s >= 1000 * unit)
                unit *= 1024;
            s = niceCeil(s / unit) * unit;
        } else {
            s = niceCeil(s);
        }
    }
    if (!qFuzzyCompare(s, m_scaleMax)) {
        m_scaleMax = s;
        emit scaleMaxChanged();
    }
}

void Graph::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

void Graph::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemVisibleHasChanged && value.boolValue && m_stale) {
        m_stale = false;
        recomputeScale();
        update();
    }
}

QSGNode *Graph::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    QSGNode *root = old ? old : new QSGNode;
    while (QSGNode *child = root->firstChild()) {
        root->removeChildNode(child);
        delete child;
    }

    const qreal w = width(), h = height();
    if (w < 4 || h < 4)
        return root;

    const qreal pad = m_lineWidth / 2 + 2.5; // room for the line and the dot
    const qreal mid = h / 2;

    auto draw = [&](Series *s, const QColor &color, bool down) {
        if (!s || s->values().size() < 2)
            return;
        const auto &all = s->values();
        const int total = int(all.size());
        const int shown = std::min(total, m_span);
        // More samples than pixels: group them into buckets about 2 px wide, keeping each
        // bucket's peak so short spikes stay visible in long ranges.
        const int maxPts = std::max(16, int(w / 2));
        const int bucket = std::max(1, (m_span + maxPts - 1) / maxPts);
        std::vector<double> vals;
        vals.reserve(shown / bucket + 2);
        // Buckets line up with the newest sample, so the right edge stays steady.
        for (int end = total; end > total - shown; end -= bucket) {
            const int start = std::max(total - shown, end - bucket);
            double peak = all[start];
            for (int i = start + 1; i < end; ++i)
                peak = std::max(peak, all[i]);
            vals.push_back(peak);
        }
        std::reverse(vals.begin(), vals.end());
        const int n = int(vals.size());
        if (n < 2)
            return;
        const int nSlots = std::max(2, (m_span + bucket - 1) / bucket);
        const qreal dx = (w - pad) / (nSlots - 1);

        qreal base, top;
        if (!m_mirrored) {
            base = h - 1;
            top = pad;
        } else {
            // Each half starts a little away from the middle, so when both sit at zero
            // they show as two lines instead of one merged line.
            const qreal half = std::min(m_mirrorGap, h / 4) / 2;
            base = down ? mid + half : mid - half;
            top = down ? h - pad : pad;
        }
        const qreal span = top - base; // negative when growing up

        std::vector<QPointF> pts;
        pts.reserve(n);
        for (int i = 0; i < n; ++i) {
            const qreal x = (w - pad) - (n - 1 - i) * dx;
            const qreal f = std::clamp((vals[i] - m_scaleMin) / std::max(1e-12, m_scaleMax - m_scaleMin), 0.0, 1.0);
            pts.emplace_back(x, base + span * f);
        }
        const auto curve = dx >= 3 ? smoothCurve(pts, std::min(base, top), std::max(base, top)) : pts;
        root->appendChildNode(fillNode(curve, base, std::abs(span), color, m_fillOpacity));
        root->appendChildNode(lineNode(curve, m_lineWidth, color));
        root->appendChildNode(dotNode(pts.back(), m_lineWidth * 1.35, color));
    };

    // The second series first, so the main one sits on top where they cross.
    draw(m_series2, m_color2, m_mirrored);
    draw(m_series, m_color, false);
    return root;
}
