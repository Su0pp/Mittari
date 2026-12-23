#include "graph.h"

#include <QSGGeometryNode>
#include <QSGVertexColorMaterial>
#include <QtMath>
#include <algorithm>
#include <cmath>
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

// Catmull-Rom through the samples, in small steps, kept between `lo` and `hi`
// so the curve never swings past zero or the top.
std::vector<QPointF> smoothCurve(const std::vector<QPointF> &p, qreal lo, qreal hi)
{
    std::vector<QPointF> out;
    if (p.size() < 3)
        return p;
    // About one step per 5 px, so a zoomed-in curve stays round
    const int steps = std::clamp(int((p[1].x() - p[0].x()) / 5), 4, 32);
    out.reserve(p.size() * size_t(steps));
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

void Graph::refresh()
{
    recomputeScale();
    update();
    emit viewUpdated();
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
            if (zoomed()) {
                // Frozen: new samples don't change it, but old ones eventually run out
                int from = 0, to = 0;
                range(source(m_series), from, to);
                if (to - from < 2)
                    resetZoom();
                return;
            }
            refresh();
        });
}

// Listens to what's drawn now: the series, or with a negative span their long-term histories
void Graph::rewatch()
{
    for (const QPointer<Series> &s : std::as_const(m_watched))
        if (s)
            disconnect(s, nullptr, this, nullptr);
    m_watched.clear();
    for (Series *s : { source(m_series), source(m_series2) })
        if (s) {
            m_watched << s;
            watch(s);
        }
}

void Graph::setSeries(Series *s)
{
    if (m_series == s)
        return;
    m_series = s;
    rewatch();
    resetZoom();
    refresh();
    emit seriesChanged();
}

void Graph::setSeries2(Series *s)
{
    if (m_series2 == s)
        return;
    m_series2 = s;
    rewatch();
    refresh();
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
GRAPH_SETTER(setJoinGaps, m_joinGaps, bool)
GRAPH_SETTER(setMirrorGap, m_mirrorGap, qreal)

void Graph::setSpan(int s)
{
    if (s > -2 && s < 2)
        s = 2;
    if (s == m_span)
        return;
    const bool wasLong = longView();
    m_span = s;
    if (longView() != wasLong)
        rewatch();
    resetZoom();
    refresh();
    emit styleChanged();
}
#undef GRAPH_SETTER

void Graph::recomputeScale()
{
    if (m_fit) {
        qreal lo = 1e300, hi = -1e300;
        for (Series *s : { source(m_series), source(m_series2) }) {
            if (!s)
                continue;
            const auto &v = s->values();
            int from = 0, to = 0;
            range(s, from, to);
            for (int i = from; i < to; ++i) {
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
        const bool moved = !qFuzzyCompare(1 + lo - pad, 1 + m_scaleMin);
        m_scaleMin = lo - pad;
        if (moved || !qFuzzyCompare(hi + pad, m_scaleMax)) {
            m_scaleMax = hi + pad;
            emit scaleMaxChanged();
        }
        return;
    }
    m_scaleMin = 0;
    qreal s = m_maxValue;
    if (s <= 0) {
        qreal peak = 0;
        for (Series *s : { source(m_series), source(m_series2) }) {
            if (!s)
                continue;
            const auto &v = s->values();
            int from = 0, to = 0;
            range(s, from, to);
            for (int i = from; i < to; ++i)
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
        refresh();
    }
}

void Graph::range(const Series *s, int &from, int &to) const
{
    from = to = 0;
    if (!s)
        return;
    const auto &t = s->times();
    if (!zoomed()) {
        to = int(t.size());
        from = std::max(0, to - std::abs(m_span));
        return;
    }
    // Times normally only go forward; if the clock was set back this is merely approximate.
    from = int(std::lower_bound(t.begin(), t.end(), m_zoomFrom) - t.begin());
    to = int(std::upper_bound(t.begin(), t.end(), m_zoomTill) - t.begin());
    to = std::max(from, to);
}

std::vector<Graph::Point> Graph::points(const Series *s, bool down, qreal *baseOut, qreal *dxOut) const
{
    std::vector<Point> pts;
    const qreal w = width(), h = height();
    int first = 0, last = 0;
    range(s, first, last);
    if (last - first < 2 || w < 4 || h < 4)
        return pts;
    const auto &all = s->values();
    const auto &times = s->times();
    const qreal pad = m_lineWidth / 2 + 2.5; // room for the line and the dot
    const qreal mid = h / 2;
    const int samples = std::max(zoomed() ? m_zoomSlots : std::abs(m_span), last - first);

    // More samples than pixels: group them into buckets about 2 px wide, keeping each
    // bucket's peak so short spikes stay visible in long ranges.
    const int maxPts = std::max(16, int(w / 2));
    const int bucket = std::max(1, (samples + maxPts - 1) / maxPts);
    const int nSlots = std::max(2, (samples + bucket - 1) / bucket);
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
    const qreal rise = top - base; // negative when growing up

    pts.reserve(size_t((last - first) / bucket + 2));
    // Buckets line up with the newest sample, so the right edge stays steady.
    int k = 0;
    for (int end = last; end > first; end -= bucket, ++k) {
        int best = std::max(first, end - bucket);
        for (int i = best + 1; i < end; ++i)
            if (all[size_t(i)] > all[size_t(best)] || (std::isnan(all[size_t(best)]) && !std::isnan(all[size_t(i)])))
                best = i;
        const double v = all[size_t(best)];
        if (std::isnan(v)) {
            if (!m_joinGaps)
                pts.push_back({ (w - pad) - k * dx, base, v, times[size_t(best)] });
            continue;
        }
        const qreal f = std::clamp((v - m_scaleMin) / std::max(1e-12, m_scaleMax - m_scaleMin), 0.0, 1.0);
        pts.push_back({ (w - pad) - k * dx, base + rise * f, v, times[size_t(best)] });
    }
    std::reverse(pts.begin(), pts.end());
    if (baseOut)
        *baseOut = base;
    if (dxOut)
        *dxOut = dx;
    return pts;
}

int Graph::nearest(const std::vector<Point> &pts, qreal x) const
{
    if (pts.size() < 2)
        return -1;
    if (m_joinGaps) { // uneven steps
        const auto it = std::min_element(pts.begin(), pts.end(), [x](const Point &a, const Point &b) { return std::abs(a.x - x) < std::abs(b.x - x); });
        return int(it - pts.begin());
    }
    const qreal dx = pts[1].x - pts[0].x;
    if (x < pts.front().x - std::max(dx, qreal(6)))
        return -1; // left of where the history starts
    return std::clamp(int(std::lround((x - pts.front().x) / dx)), 0, int(pts.size()) - 1);
}

QVariantMap Graph::pointAt(qreal x) const
{
    const auto a = points(source(m_series), false);
    const int i = nearest(a, x);
    if (i < 0)
        return {};
    QVariantMap m{ { QStringLiteral("x"), a[size_t(i)].x }, { QStringLiteral("y"), a[size_t(i)].y },
                   { QStringLiteral("value"), a[size_t(i)].value }, { QStringLiteral("time"), double(a[size_t(i)].time) } };
    const auto b = points(source(m_series2), m_mirrored);
    const int j = nearest(b, a[size_t(i)].x);
    if (j >= 0) {
        m.insert(QStringLiteral("y2"), b[size_t(j)].y);
        m.insert(QStringLiteral("value2"), b[size_t(j)].value);
    }
    return m;
}

bool Graph::zoomTo(qreal x1, qreal x2)
{
    if (x1 > x2)
        std::swap(x1, x2);
    const auto pts = points(source(m_series), false);
    if (pts.size() < 2 || x2 < pts.front().x)
        return false;
    const int i = std::max(0, nearest(pts, std::max(x1, pts.front().x)));
    const int j = std::max(0, nearest(pts, x2));
    const qint64 from = pts[size_t(i)].time, till = pts[size_t(j)].time;
    const auto &t = source(m_series)->times();
    const auto count = std::upper_bound(t.begin(), t.end(), till) - std::lower_bound(t.begin(), t.end(), from);
    if (count < 4)
        return false; // nothing to see in two or three samples
    m_zoomFrom = from;
    m_zoomTill = till;
    m_zoomSlots = int(count);
    emit zoomChanged();
    refresh();
    return true;
}

void Graph::resetZoom()
{
    if (!zoomed())
        return;
    m_zoomFrom = m_zoomTill = 0;
    m_zoomSlots = 0;
    emit zoomChanged();
    refresh();
}

QSGNode *Graph::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    QSGNode *root = old ? old : new QSGNode;
    while (QSGNode *child = root->firstChild()) {
        root->removeChildNode(child);
        delete child;
    }

    auto draw = [&](Series *s, const QColor &color, bool down) {
        qreal base = 0, dx = 0;
        const auto p = points(s, down, &base, &dx);
        if (p.size() < 2)
            return;
        const qreal pad = m_lineWidth / 2 + 2.5;
        const qreal top = down ? height() - pad : pad;
        // One curve per stretch without gaps
        for (size_t i = 0; i < p.size();) {
            if (std::isnan(p[i].value)) {
                ++i;
                continue;
            }
            std::vector<QPointF> pts;
            for (; i < p.size() && !std::isnan(p[i].value); ++i)
                pts.emplace_back(p[i].x, p[i].y);
            if (pts.size() == 1) { // a lone point still needs some width to be seen
                pts.insert(pts.begin(), pts[0] - QPointF(1, 0));
                pts[1].rx() += 1;
            }
            const auto curve = dx >= 3 ? smoothCurve(pts, std::min(base, top), std::max(base, top)) : pts;
            root->appendChildNode(fillNode(curve, base, std::abs(top - base), color, m_fillOpacity));
            root->appendChildNode(lineNode(curve, m_lineWidth, color));
        }
        if (!zoomed() && !std::isnan(p.back().value)) // the dot marks "now"
            root->appendChildNode(dotNode({ p.back().x, p.back().y }, m_lineWidth * 1.35, color));
    };

    // The second series first, so the main one sits on top where they cross.
    draw(source(m_series2), m_color2, m_mirrored);
    draw(source(m_series), m_color, false);
    return root;
}
