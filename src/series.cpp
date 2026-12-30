#include "series.h"

#include "history.h"

#include <QDateTime>

#include <algorithm>
#include <cmath>

Series::Series(int capacity, QObject *parent)
    : QObject(parent)
    , m_capacity(capacity)
{
}

bool Series::average(double *out) const
{
    if (m_count == 0)
        return false;
    *out = m_sum / m_count;
    return true;
}

void Series::prependMinutes(const std::vector<float> &minutes, qint64 end, int interval)
{
    if (minutes.empty() || interval <= 0)
        return;
    const qint64 first = (end - qint64(minutes.size()) + 1) * 60000;
    // Between the middles of two minutes the line goes straight from one to the other
    auto at = [&](qint64 t) -> double {
        const double pos = double(t - first) / 60000 - 0.5;
        const qint64 own = (t - first) / 60000, a = qint64(std::floor(pos));
        auto value = [&](qint64 i) { return i >= 0 && i < qint64(minutes.size()) ? double(minutes[size_t(i)]) : std::nan(""); };
        const double va = value(a), vb = value(a + 1);
        if (std::isnan(va) || std::isnan(vb))
            return value(own);
        return va + (vb - va) * (pos - double(a));
    };
    qint64 t = m_times.empty() ? QDateTime::currentMSecsSinceEpoch() : m_times.front();
    std::vector<std::pair<qint64, double>> older;
    size_t useful = 0; // up to the oldest real value
    for (t -= interval; t >= first && int(m_values.size() + older.size()) < m_capacity; t -= interval) {
        older.emplace_back(t, at(t));
        if (!std::isnan(older.back().second))
            useful = older.size();
    }
    for (size_t i = 0; i < useful; ++i) {
        m_times.push_front(older[i].first);
        m_values.push_front(older[i].second);
    }
    if (useful > 0)
        emit updated();
}

void Series::respace(int interval)
{
    if (m_values.size() < 2 || interval <= 0)
        return;
    const std::vector<double> v(m_values.begin(), m_values.end());
    const std::vector<qint64> t(m_times.begin(), m_times.end());
    std::deque<double> values;
    std::deque<qint64> times;
    size_t j = v.size(); // samples from j on have been used
    for (qint64 at = t.back(); at >= t.front() && int(values.size()) < m_capacity; at -= interval) {
        // The average of what falls into this step, or else a point on the line between the
        // samples around it
        double sum = 0;
        int n = 0;
        while (j > 0 && t[j - 1] > at - interval) {
            --j;
            if (t[j] <= at && !std::isnan(v[j])) {
                sum += v[j];
                ++n;
            }
        }
        double value = std::nan("");
        if (n > 0) {
            value = sum / n;
        } else {
            const size_t b = size_t(std::upper_bound(t.begin(), t.end(), at) - t.begin());
            if (b > 0 && b < v.size())
                value = v[b - 1] + (v[b] - v[b - 1]) * double(at - t[b - 1]) / double(std::max<qint64>(1, t[b] - t[b - 1]));
        }
        values.push_front(value);
        times.push_front(at);
    }
    m_values = std::move(values);
    m_times = std::move(times);
    emit updated();
}

bool Series::takeAverage(double *out)
{
    if (!average(out))
        return false;
    m_sum = 0;
    m_count = 0;
    return true;
}

Series *Series::longTerm() const
{
    return m_key.isEmpty() || !History::instance() ? nullptr : History::instance()->longTerm(m_key);
}

void Series::assignMinutes(const std::vector<float> &values, qint64 end)
{
    m_values.assign(values.begin(), values.end());
    m_times.resize(values.size());
    const qint64 first = end - qint64(values.size()) + 1;
    for (size_t i = 0; i < m_times.size(); ++i)
        m_times[i] = (first + qint64(i)) * 60000;
    emit updated();
}

void Series::pushMinute(float value, qint64 minute)
{
    m_values.push_back(value);
    m_times.push_back(minute * 60000);
    while (int(m_values.size()) > m_capacity) {
        m_values.pop_front();
        m_times.pop_front();
    }
    emit updated();
}

void Series::assign(const std::vector<double> &values, const std::vector<qint64> &times)
{
    m_values.assign(values.begin(), values.end());
    m_times.assign(times.begin(), times.end());
    emit updated();
}

void Series::push(double value)
{
    m_sum += value;
    ++m_count;
    m_values.push_back(value);
    m_times.push_back(QDateTime::currentMSecsSinceEpoch());
    while (int(m_values.size()) > m_capacity) {
        m_values.pop_front();
        m_times.pop_front();
    }
    emit updated();
}

void Series::copyFrom(const Series &other)
{
    m_values = other.m_values;
    m_times = other.m_times;
    emit updated();
}

double Series::peak() const
{
    double top = 0;
    for (double v : m_values)
        top = std::max(top, v); // passes over NaN
    return top;
}

void Series::clear()
{
    m_values.clear();
    m_times.clear();
    emit updated();
}
