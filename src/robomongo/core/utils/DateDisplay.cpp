#include "robomongo/core/utils/DateDisplay.h"

#include <QDateTime>
#include <QStringList>
#include <QTimeZone>

#include <cstdio>

#include "robomongo/shell/db/ptimeutil.h"

namespace Robomongo
{
    namespace
    {
        QString g_zoneId;

        boost::posix_time::ptime epoch()
        {
            return boost::posix_time::ptime(boost::gregorian::date(1970, 1, 1));
        }
    }

    void DateDisplay::setZoneId(const QString &zoneId)
    {
        g_zoneId = zoneId;
    }

    QString DateDisplay::zoneId()
    {
        return g_zoneId;
    }

    QString DateDisplay::systemZoneId()
    {
        QByteArray const id = QTimeZone::systemTimeZoneId();
        return QString::fromUtf8(id);
    }

    QStringList DateDisplay::defaultZoneOptions()
    {
        QStringList options;
        QString const system = systemZoneId();
        if (!system.isEmpty())
            options << system;
        return options;
    }

    std::string DateDisplay::iso(const boost::posix_time::ptime &pt,
                                 bool useTseparator,
                                 bool localFormat)
    {
        // UTC, or "local" without a custom zone: keep the shell behaviour.
        QTimeZone const zone(g_zoneId.toUtf8());
        if (!localFormat || g_zoneId.isEmpty() || !zone.isValid())
            return miutil::isotimeString(pt, useTseparator, localFormat);

        if (pt.is_special())
            return "";

        // Shift the instant by the offset the zone had at that very moment, so
        // DST transitions are respected (unlike the shell's local formatting).
        long long const millis =
            (pt - epoch()).total_milliseconds();

        QDateTime const utcInstant = QDateTime::fromMSecsSinceEpoch(millis, Qt::UTC);
        int const offsetSeconds = zone.offsetFromUtc(utcInstant);

        boost::posix_time::ptime const shifted =
            epoch() + boost::posix_time::millisec(millis + offsetSeconds * 1000LL);

        boost::gregorian::date const d(shifted.date());
        boost::posix_time::time_duration const t(shifted.time_of_day());

        char const separator = useTseparator ? 'T' : ' ';
        int const offsetMinutes = offsetSeconds / 60;
        int const offsetHours = offsetMinutes / 60;
        int const offsetRemainder = std::abs(offsetMinutes % 60);

        char buffer[80] = {0};
        std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d%c%02d:%02d:%02d.%03d%c%02d:%02d",
            static_cast<int>(d.year()), d.month().as_number(), d.day().as_number(), separator,
            t.hours(), t.minutes(), t.seconds(),
            static_cast<int>(t.total_milliseconds()) % 1000,
            offsetSeconds < 0 ? '-' : '+',
            std::abs(offsetHours), offsetRemainder);

        return std::string(buffer);
    }
}
