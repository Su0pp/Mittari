#pragma once

#include <QByteArray>
#include <QFile>
#include <QString>

#include <fcntl.h>
#include <unistd.h>

// Small helpers for /sys and /proc files. MITTARI_SYSFS=/some/dir puts a fake /sys tree
// in front of the GPU and sensor paths, for testing hardware the machine doesn't have.
namespace sysfs {

inline const QString &root()
{
    static const QString r = qEnvironmentVariable("MITTARI_SYSFS");
    return r;
}

inline QString path(const QString &p) { return root() + p; }

// These files report a size of 0, so read until the end.
inline QByteArray read(const QString &p, int limit = 1 << 16)
{
    const QByteArray name = QFile::encodeName(p);
    const int fd = ::open(name.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    QByteArray out;
    char buf[4096];
    ssize_t n;
    while ((n = ::read(fd, buf, sizeof buf)) > 0) {
        out.append(buf, int(n));
        if (out.size() >= limit)
            break;
    }
    ::close(fd);
    return out;
}

inline QString text(const QString &p) { return QString::fromUtf8(read(p).trimmed()); }

inline double number(const QString &p, double fallback = -1)
{
    bool ok = false;
    const double v = read(p, 256).trimmed().toDouble(&ok);
    return ok ? v : fallback;
}

// A device the kernel has powered down to save energy; reading its files would wake it
inline bool asleep(const QString &device)
{
    return !device.isEmpty() && read(device + QStringLiteral("/power/runtime_status"), 64).startsWith("suspended");
}

// "Core 2" before "Core 10", without relying on the locale's collator.
inline bool naturalLess(const QString &a, const QString &b)
{
    int i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].isDigit() && b[j].isDigit()) {
            int si = i, sj = j;
            while (i < a.size() && a[i].isDigit()) ++i;
            while (j < b.size() && b[j].isDigit()) ++j;
            const qlonglong x = a.mid(si, i - si).toLongLong(), y = b.mid(sj, j - sj).toLongLong();
            if (x != y)
                return x < y;
        } else {
            const QChar ca = a[i].toLower(), cb = b[j].toLower();
            if (ca != cb)
                return ca < cb;
            ++i;
            ++j;
        }
    }
    return a.size() - i < b.size() - j;
}

} // namespace sysfs
