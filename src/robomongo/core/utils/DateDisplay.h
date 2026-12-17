#pragma once

#include <QString>
#include <string>

#include <boost/date_time/posix_time/posix_time.hpp>

namespace Robomongo
{
    /**
     * @brief How BSON dates are rendered in the UI and in exports.
     *
     * The legacy shell formatter (miutil::isotimeString) only knows about UTC and
     * "the local zone of the machine". To let the user pick any IANA time zone
     * from the menu, the selected zone is kept here and used when the caller asks
     * for a "local" format.
     *
     * An empty zone id means "the real system zone" (the historical behaviour).
     */
    class DateDisplay
    {
    public:
        /** IANA id used for "local" formatting; empty means the system zone. */
        static void setZoneId(const QString &zoneId);
        static QString zoneId();

        /**
         * @brief Formats a timestamp the same way the shell does.
         * @param useTseparator true -> "YYYY-MM-DDTHH:MM:SS.mmm", false -> space.
         * @param localFormat  true -> use the configured zone (or the system one).
         */
        static std::string iso(const boost::posix_time::ptime &pt,
                               bool useTseparator,
                               bool localFormat);

        /** IANA ids the user enabled for the "Display Dates In" menu. */
        static QStringList defaultZoneOptions();

        /** IANA id of the machine, used as a seed/default. */
        static QString systemZoneId();
    };
}
