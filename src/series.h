#pragma once

#include <QObject>
#include <QQmlEngine>
#include <deque>

// A rolling history of one value, newest last, with the time of each sample.
class Series : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Series come from SystemMonitor")

    Q_PROPERTY(double last READ last NOTIFY updated)
    Q_PROPERTY(double peak READ peak NOTIFY updated)

public:
    explicit Series(int capacity = 120, QObject *parent = nullptr);

    void push(double value); // stamped with the current time
    void copyFrom(const Series &other);
    void clear();
    const std::deque<double> &values() const { return m_values; }
    // Milliseconds since the epoch, one per value
    const std::deque<qint64> &times() const { return m_times; }
    int capacity() const { return m_capacity; }
    double last() const { return m_values.empty() ? 0 : m_values.back(); }
    double peak() const;

signals:
    void updated();

private:
    std::deque<double> m_values;
    std::deque<qint64> m_times;
    int m_capacity;
};
