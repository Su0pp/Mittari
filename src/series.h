#pragma once

#include <QObject>
#include <QQmlEngine>
#include <deque>

// A rolling history of one value, newest last.
class Series : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Series come from SystemMonitor")

    Q_PROPERTY(double last READ last NOTIFY updated)
    Q_PROPERTY(double peak READ peak NOTIFY updated)

public:
    explicit Series(int capacity = 120, QObject *parent = nullptr);

    void push(double value);
    void clear();
    const std::deque<double> &values() const { return m_values; }
    int capacity() const { return m_capacity; }
    double last() const { return m_values.empty() ? 0 : m_values.back(); }
    double peak() const;

signals:
    void updated();

private:
    std::deque<double> m_values;
    int m_capacity;
};
