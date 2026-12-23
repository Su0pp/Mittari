#include "series.h"

#include <QDateTime>

#include <algorithm>

Series::Series(int capacity, QObject *parent)
    : QObject(parent)
    , m_capacity(capacity)
{
}

void Series::push(double value)
{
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
    return m_values.empty() ? 0 : *std::max_element(m_values.begin(), m_values.end());
}

void Series::clear()
{
    m_values.clear();
    m_times.clear();
    emit updated();
}
