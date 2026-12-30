#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <deque>
#include <vector>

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

    // Its name in the long-term history (see History), or empty when it isn't kept there
    QString key() const { return m_key; }
    void setKey(const QString &k) { m_key = k; }
    // The average of what was pushed since the last call. False when nothing was.
    bool takeAverage(double *out);
    bool average(double *out) const; // the same, without starting over
    // Puts what was measured before in front: a value per minute (NaN: not recorded), the
    // last one for the minute `end`. It's drawn out to one sample every `interval` ms.
    void prependMinutes(const std::vector<float> &minutes, qint64 end, int interval);
    // For another sampling interval: graphs count samples, so what was measured is spread out
    // or drawn together to one value every `interval` ms
    void respace(int interval);
    // The same thing over the last week, a value per minute (NaN: not recorded)
    Series *longTerm() const;
    // For those: everything at once, ending at minute `end` since 1970, and one more minute
    void assignMinutes(const std::vector<float> &values, qint64 end);
    void pushMinute(float value, qint64 minute);
    void assign(const std::vector<double> &values, const std::vector<qint64> &times);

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
    QString m_key;
    double m_sum = 0; // since takeAverage()
    int m_count = 0;
};
