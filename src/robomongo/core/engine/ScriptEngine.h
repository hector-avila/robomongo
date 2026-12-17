#pragma once

#include <QObject>
#include <QMutex>
#include <mongo/scripting/engine.h>
//#include <third_party/js-1.7/jsparse.h>

#include "robomongo/core/domain/MongoShellResult.h"
#include "robomongo/core/Enums.h"
#include "robomongo/core/events/MongoEvents.h"   // LogEvent::LogLevel

namespace Robomongo
{
    class ConnectionSettings;

    class ScriptEngine : public QObject
    {
        Q_OBJECT

    public:
        ScriptEngine(ConnectionSettings *connection, int timeoutSec);
        ~ScriptEngine();

        void init(const std::string& serverAddr = "", const std::string& dbName = "");

        /**
         * @brief Object used to route log messages from the worker thread.
         *
         * LOG_MSG only works in the main thread, so the owner (MongoWorker) passes
         * itself here and messages are delivered through sendLog().
         */
        void setLogSender(QObject *sender) { _logSender = sender; }
        MongoShellExecResult exec(const std::string &script, const std::string &dbName = std::string(),
                                  AggrInfo aggrInfo = AggrInfo());
        void interrupt();

        void use(const std::string &dbName);
        void setBatchSize(int batchSize);
        void ping();
        QStringList complete(const std::string &prefix, const AutocompletionMode mode);

        void invalidateDbCollectionsCache();

        bool failedScope() const { return _failedScope; }

        void changeTimeout(int newTimeout) { _timeoutSec = newTimeout; }

    private:
        void logMessage(LogEvent::LogLevel const& level, std::string const& message);

        ConnectionSettings *_connection;

        MongoShellResult prepareResult(const std::string &type, const std::string &output, 
                                       const std::vector<MongoDocumentPtr> &objects, qint64 elapsedms,
                                       const std::string &statement, AggrInfo aggrInfo = AggrInfo());

        MongoShellExecResult prepareExecResult(
            const std::vector<MongoShellResult> &results, bool timeoutReached = false);

        std::string loadFile(const QString &path, bool throwOnError);
        std::string getString(const char *fieldName);
        bool statementize(
            const std::string &script, std::vector<std::string> &outVec, std::string &outError);

        int _timeoutSec;
        mongo::ScriptEngine *_engine;
        std::unique_ptr<mongo::Scope> _scope; // MozJSProxyScope
        bool _failedScope = false;
        QObject *_logSender = nullptr;
        QMutex _mutex;
        bool _initialized;
    };
}
