#include "series.h"

#include <algorithm>

Series::Series(int capacity, QObject *parent)
    : QObject(parent)
    , m_capacity(capacity)
{
}

void Series::push(double value)
{
    m_values.push_back(value);
    while (int(m_values.size()) > m_capacity)
        m_values.pop_front();
    emit updated();
}

double Series::peak() const
{
    return m_values.empty() ? 0 : *std::max_element(m_values.begin(), m_values.end());
}

void Series::clear()
{
    m_values.clear();
    emit updated();
}
