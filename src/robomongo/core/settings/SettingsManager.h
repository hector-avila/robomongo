#pragma once

#include <QString>
#include <QVariantMap>
#include <QSet>
#include <QDir>

#include <vector>
#include <cstdlib>

#include "robomongo/core/Enums.h"
#include "robomongo/core/settings/ConnectionGroup.h"
#include "robomongo/core/settings/SettingsPaths.h"

namespace Robomongo
{
    class ConnectionSettings;
    struct ConfigFileAndImportFunction;
        
    /**
     * @brief On-disk locations.
     *
     * These used to be namespace scope constants, but computing them required Qt
     * (QDir::homePath) at static initialization time, which crashed before the Qt
     * runtime was ready. They are functions now, so they are evaluated on use.
     */
    inline QString cacheDirectory() { return SettingsPaths::cacheDir() + QLatin1Char('/'); }
    inline QString configDirectory() { return SettingsPaths::home() + QLatin1Char('/'); }
    inline QString configFilePath() { return SettingsPaths::jsonFile(); }

/* ----------------------------- SettingsManager ------------------------------ */

    /**
     * @brief SettingsManager gives you access to all settings, that is used
     *        by Robomongo. It can load() and save() them. Config file usually
     *        located here: ~/.config/robomongo/robomongo.json
     *
     *        You can access this manager via:
     *        AppRegistry::instance().settingsManager()
     *
     * @threadsafe no
     */
    class SettingsManager
    {
    public:
        typedef std::vector<ConnectionSettings *> ConnectionSettingsContainerType;
        typedef QList<ConnectionGroup> ConnectionGroupContainerType;
        typedef QMap<QString, QVariant> ToolbarSettingsContainerType;

        /**
         * @brief Creates SettingsManager for config file in default location
         *        (usually ~/.config/robomongo/robomongo.json)
         */
        SettingsManager();

        /**
         * @brief Cleanup owned objects
         */
        ~SettingsManager();

        /**
         * @brief Load settings from config file.
         * @return true if success, false otherwise
         */
        bool load();

        /**
         * @brief Saves all settings to config file.
         * @return true if success, false otherwise
         */
        bool save();

        /**
         * @brief Adds connection to the end of list.
         * Connection now will be owned by SettingsManager.
         */
        static void addConnection(ConnectionSettings *connection);

        /**
         * @brief Removes connection by index
         */
        void removeConnection(ConnectionSettings *connection);


        /**
        * @brief  Finds and returns original (non-clone) connection settings which is 
        *         loaded/saved from/into Robomongo config. file.
        * @return If uniqueID is valid returns original connection settings, 
        *         nullptr otherwise.
        */
        ConnectionSettings* getConnectionSettingsByUuid(QString const& uuid) const;
        ConnectionSettings* getConnectionSettingsByUuid(std::string const& uuid) const;

        void reorderConnections(const ConnectionSettingsContainerType &connections);

        void setToolbarSettings(QString toolbarName, bool visible);

        /**
         * @brief Returns list of connections
         */
        ConnectionSettingsContainerType connections() const { return _connections; }

        /**
         * @brief Connection groups (tree in the connections dialog).
         */
        static ConnectionGroupContainerType groups() { return _groups; }
        static ConnectionGroup *findGroup(const QString &uuid);
        static void addGroup(const ConnectionGroup &group);
        static void removeGroup(const QString &uuid);
        static void renameGroup(const QString &uuid, const QString &name);
        static void moveGroup(const QString &uuid, const QString &parentUuid, int order);
        static void setGroupOrder(const QString &uuid, int order);

        /**
         * @brief True when 'groupUuid' is 'possibleAncestorUuid' or one of its descendants.
         */
        static bool isGroupDescendant(const QString &groupUuid, const QString &possibleAncestorUuid);

        /** "parent / child" path of a group (empty for the root). */
        static QString groupPath(const QString &groupUuid);

        /** Connections in the same order they appear in the connections tree. */
        static ConnectionSettingsContainerType connectionsInTreeOrder();

        ToolbarSettingsContainerType toolbars() const { return _toolbars; }

        void setUuidEncoding(UUIDEncoding encoding) { _uuidEncoding = encoding; }
        UUIDEncoding uuidEncoding() const { return _uuidEncoding; }

        /**
         * @brief UTC or "the zone selected in timeZoneId()".
         */
        void setTimeZone(SupportedTimes timeZ) { _timeZone = timeZ; }
        SupportedTimes timeZone() const { return _timeZone; }

        /**
         * @brief IANA zone used when timeZone() is LocalTime.
         *
         * Empty means "the system zone of this machine".
         */
        void setTimeZoneId(const QString &id) { _timeZoneId = id; }
        QString timeZoneId() const { return _timeZoneId; }

        /**
         * @brief IANA zones offered in the "Display Dates In" menu.
         */
        void setTimeZoneOptions(const QStringList &ids) { _timeZoneOptions = ids; }
        QStringList timeZoneOptions() const { return _timeZoneOptions; }

        void setViewMode(ViewMode viewMode) { _viewMode = viewMode; }
        ViewMode viewMode() const { return _viewMode; }

        void setAutocompletionMode(AutocompletionMode mode) { _autocompletionMode = mode; }
        AutocompletionMode autocompletionMode() const { return _autocompletionMode; }

        void setAutoExpand(bool isExpand) { _autoExpand = isExpand; }
        bool autoExpand() const { return _autoExpand; }

        void setAutoExec(bool isAutoExec) { _autoExec = isAutoExec; }
        bool autoExec() const { return _autoExec; }

        void setMinimizeToTray(bool isMinimizingToTray) { _minimizeToTray = isMinimizingToTray; }
        bool minimizeToTray() const { return _minimizeToTray; }

        void setLineNumbers(bool showLineNumbers) { _lineNumbers = showLineNumbers; }
        bool lineNumbers() const { return _lineNumbers; }

        void setDisableConnectionShortcuts(bool isDisable) { _disableConnectionShortcuts = isDisable; }
        bool disableConnectionShortcuts() const { return _disableConnectionShortcuts; }

        void addAcceptedEulaVersion(QString const& version) { _acceptedEulaVersions.insert(version); }
        QSet<QString> const& acceptedEulaVersions() const { return _acceptedEulaVersions; }

        QSet<QString>::iterator addDbVersionConnected(QString const& version) { 
            return _dbVersionsConnected.insert(version); 
        }
        QSet<QString> const& dbVersionsConnected() const { return _dbVersionsConnected; }

        void setCheckForUpdates(bool checkForUpdates) { _checkForUpdates = checkForUpdates; }
        bool checkForUpdates() const { return _checkForUpdates; }

        void setBatchSize(int batchSize) { _batchSize = batchSize; }
        int batchSize() const { return _batchSize; }

        QString currentStyle() const { return _currentStyle; }
        void setCurrentStyle(const QString& style);

        QString textFontFamily() const { return _textFontFamily; }
        void setTextFontFamily(const QString& fontFamily);

        int textFontPointSize() const { return _textFontPointSize; }
        void setTextFontPointSize(int pointSize);

        int mongoTimeoutSec() const { return _mongoTimeoutSec; }
        int shellTimeoutSec() const { return _shellTimeoutSec; }

        void setShellTimeoutSec(int newValue) { _shellTimeoutSec = std::abs(newValue); }

        // True when settings from previous versions of Robomongo are imported
        void setImported(bool imported) { _imported = imported; }
        bool imported() const { return _imported; }

        /* ------------------------------------------------------------------ */
        /* AI assistant (OpenRouter)                                          */
        /* ------------------------------------------------------------------ */

        void setAiEnabled(bool enabled) { _aiEnabled = enabled; }
        bool aiEnabled() const { return _aiEnabled; }

        /**
         * @brief Stores the OpenRouter API key encrypted on disk.
         */
        void setAiApiKey(QString const& apiKey);

        /**
         * @brief Returns the decrypted OpenRouter API key (empty if not set).
         */
        QString aiApiKey() const;

        bool hasAiApiKey() const { return !_aiApiKeyEncrypted.isEmpty(); }

        void setAiModel(QString const& model) { _aiModel = model; }
        QString aiModel() const { return _aiModel; }

        void setAiTemperature(double temperature);
        double aiTemperature() const { return _aiTemperature; }

        void setAiIncludeSampleValues(bool include) { _aiIncludeSampleValues = include; }
        bool aiIncludeSampleValues() const { return _aiIncludeSampleValues; }

        void setAiSampleSize(int sampleSize);
        int aiSampleSize() const { return _aiSampleSize; }

        void setAiStreaming(bool streaming) { _aiStreaming = streaming; }
        bool aiStreaming() const { return _aiStreaming; }

        void setAiReasoning(bool enabled) { _aiReasoning = enabled; }
        bool aiReasoning() const { return _aiReasoning; }

        /* ------------------------------------------------------------------ */
        /* Master password and auto-lock                                       */
        /* ------------------------------------------------------------------ */

        /**
         * @brief True when a master password is configured (a vault exists).
         */
        bool masterPasswordEnabled() const { return SettingsPaths::hasVault(); }

        /** Auto-lock after N minutes of inactivity. 0 means never. */
        void setAutoLockMinutes(int minutes);
        int autoLockMinutes() const { return _autoLockMinutes; }

        /** True once the shell-script import was offered (never asked twice). */
        void setShellScriptImportAsked(bool asked) { _shellScriptImportAsked = asked; }
        bool shellScriptImportAsked() const { return _shellScriptImportAsked; }

        /** True when the user chose "not now" in the master password prompt. */
        void setMasterPasswordPromptSkipped(bool skipped) { _masterPasswordPromptSkipped = skipped; }
        bool masterPasswordPromptSkipped() const { return _masterPasswordPromptSkipped; }

        /**
         * @brief Encrypts the current catalog with 'key' and writes the vault,
         *        removing the plaintext catalog.
         */
        bool enableMasterPassword(const QByteArray &key, QString *error = nullptr);
        bool enableMasterPassword(const QByteArray &key, const QByteArray &salt,
                                  QString *error = nullptr);

        /**
         * @brief Re-encrypts the catalog with a new key (password change).
         */
        bool changeMasterPassword(const QByteArray &newKey, QString *error = nullptr);

        /**
         * @brief Removes the vault and writes a plaintext catalog again.
         */
        bool disableMasterPassword(QString *error = nullptr);

        /**
         * @brief Encrypts and writes the vault, removing the plaintext catalog.
         */
        bool writeVault(QString *error = nullptr);

        /**
         * @brief Serialized catalog (what gets written to disk).
         */
        QByteArray serialize() const;

        /**
         * @brief Replaces a connection in place (used by the backup import).
         */
        void replaceConnection(ConnectionSettings *existing, ConnectionSettings *replacement);

        void setAiMaxContextFields(int maxFields);
        int aiMaxContextFields() const { return _aiMaxContextFields; }

        QString anonymousID() const { return _anonymousID; }

        void addCacheData(QString const& key, QVariant const& value);
        QVariant cacheData(QString const& key) const;

        void setProgramExitedNormally(bool value) { _programExitedNormally = value; }
        bool programExitedNormally() const { return _programExitedNormally; }

        // Designed to be set only by human users
        bool disableHttpsFeatures() const { return _disableHttpsFeatures; }
        bool debugMode() const { return _debugMode; }

        /**
         * Returns number of imported connections
         */
        int importedConnectionsCount();

    private:

        /**
         * Load settings from the map. Existing settings will be overwritten.
         */
        void loadFromMap(QVariantMap &map);

        /**
         * Save all settings to map.
         */
        QVariantMap convertToMap() const;

        // Find existing anonymousID from Robomongo and 3T config files, if not found create
        // a new anonymousID.
        QString getOrCreateAnonymousID(QVariantMap const& map) const;

        /**
         * Load connection settings from previous versions of Robomongo
         */
        void importFromOldVersion();

        // Imports connections from oldConfigFilePath into current config file
        bool importFromFile(QString const& oldConfigFilePath);
        
        static bool importConnectionsFrom_0_8_5();

        /**
         * @brief Version of settings schema currently loaded
         */
        QString _version;

        UUIDEncoding _uuidEncoding;
        SupportedTimes _timeZone;
        QString _timeZoneId;
        QStringList _timeZoneOptions;
        ViewMode _viewMode;
        AutocompletionMode _autocompletionMode;
        bool _autoExpand;
        bool _autoExec;
        bool _minimizeToTray;
        bool _lineNumbers;
        bool _disableConnectionShortcuts;
        bool _programExitedNormally = true;
        bool _disableHttpsFeatures = false;
        bool _debugMode = false;
        QSet<QString> _acceptedEulaVersions;
        QSet<QString> _dbVersionsConnected;
        int _batchSize;
        bool _checkForUpdates = true;

        // AI assistant (OpenRouter)
        bool _aiEnabled = false;
        QString _aiApiKeyEncrypted;
        QString _aiModel;
        double _aiTemperature = 0.2;
        bool _aiIncludeSampleValues = false;
        int _aiSampleSize = 25;
        int _aiMaxContextFields = 80;
        bool _aiStreaming = true;
        bool _aiReasoning = true;

        int _autoLockMinutes = 0;
        bool _masterPasswordPromptSkipped = false;
        bool _shellScriptImportAsked = false;
        bool _vaultWriteAttempted = false;
        QString _currentStyle;
        QString _textFontFamily;
        int _textFontPointSize;

        int _mongoTimeoutSec;
        int _shellTimeoutSec;

        // True when settings from previous versions of Robomongo are imported
        bool _imported;
        
        /**
        * @brief This is an anonymous string taken from QUuid that is generated when Robomongo 
        *        is first installed on a user's machine and then launched for the first time  
        *        It stays the same throughout all upgrades.
        */
        QString _anonymousID;

        // Various cache data
        QMap<QString, QVariant> _cacheData;

        /**
         * @brief List of connections
         */
        static std::vector<ConnectionSettings*> _connections;

        // Connection tree groups.
        static QList<ConnectionGroup> _groups;

        ToolbarSettingsContainerType _toolbars;

        // List of config. file absolute paths of old versions
        // Must be updated with care and with every new version. Details on cpp file.       
        static std::vector<QString> const _configFilesOfOldVersions;
    };
}
