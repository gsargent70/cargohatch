#include "updaterule.h"

#include <QSettings>

bool UpdateRule::replaces(const File &from, const File &to) const {
    if (newer && from.modified.isValid() && to.modified.isValid()) {
        const qint64 ms = to.modified.msecsTo(from.modified);
        const qint64 slack = qint64(seconds) * 1000;
        const bool hour = ignoreHour && qAbs(ms - 3600000) <= slack;
        if (ms > slack && !hour)
            return true;
    }
    if (!from.hasSize || !to.hasSize)
        return false;
    const qint64 more = from.size - to.size;
    const qint64 slack = qint64(kilobytes) * 1024;
    return (larger && more > slack) || (smaller && -more > slack);
}

void UpdateRule::save(QSettings &s) const {
    s.setValue("missing", missing);
    s.setValue("newer", newer);
    s.setValue("larger", larger);
    s.setValue("smaller", smaller);
    s.setValue("seconds", seconds);
    s.setValue("ignoreHour", ignoreHour);
    s.setValue("kilobytes", kilobytes);
}

UpdateRule UpdateRule::load(QSettings &s) {
    UpdateRule r;
    r.missing = s.value("missing", r.missing).toBool();
    r.newer = s.value("newer", r.newer).toBool();
    r.larger = s.value("larger", r.larger).toBool();
    r.smaller = s.value("smaller", r.smaller).toBool();
    r.seconds = qBound(0, s.value("seconds", r.seconds).toInt(), kMostSeconds);
    r.ignoreHour = s.value("ignoreHour", r.ignoreHour).toBool();
    r.kilobytes = qBound(0, s.value("kilobytes", r.kilobytes).toInt(), kMostKilobytes);
    return r;
}
