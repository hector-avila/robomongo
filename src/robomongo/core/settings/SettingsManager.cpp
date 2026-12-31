#include "robomongo/core/settings/SettingsManager.h"

#include <QDir>
#include <QFile>
#include <QVariantList>
#include <QUuid>
#include <QJsonArray>
#include <QXmlStreamReader>
#include <QDirIterator>
#include <QBuffer>
#include <QHash>
#include <algorithm>
#include <functional>

#include "robomongo/core/shell/ShellRc.h"
#include "robomongo/core/vault/Vault.h"
#include "robomongo/core/vault/VaultSession.h"

#include <parser.h>
#include <serializer.h>

#include "robomongo/core/settings/ConnectionSettings.h"
#include "robomongo/core/settings/CredentialSettings.h"
#include "robomongo/core/settings/SshSettings.h"
#include "robomongo/core/settings/SslSettings.h"
#include "robomongo/core/utils/Logger.h"
#include "robomongo/core/utils/QtUtils.h"
#include "robomongo/core/utils/DateDisplay.h"
#include "robomongo/core/utils/StdUtils.h"
#include "robomongo/gui/AppStyle.h"
#include "robomongo/utils/common.h"
#include "robomongo/utils/qzip/qzipreader_p.h"
#include "robomongo/utils/RoboCrypt.h"

namespace Robomongo
{
    // 3T config files
    auto const Studio3T_PropertiesDat {
        QString("%1/.3T/studio-3t/properties.dat").arg(QDir::homePath())
    };
    auto const DataMongodb_PropertiesDat { 
        QString("%1/.3T/data-man-mongodb/properties.dat").arg(QDir::homePath())
    };
    auto const MongoChefPro_PropertiesDat {
        QString("%1/.3T/mongochef-pro/properties.dat").arg(QDir::homePath())
    };
    auto const MongoChefEnt_PropertiesDat {
        QString("%1/.3T/mongochef-enterprise/properties.dat").arg(QDir::homePath())
    };

    const std::vector<std::pair<QString, QString>> S_3T_ZipFile_And_ConfigFile_List
    {
        { Studio3T_PropertiesDat, "Studio3T.properties" },
        { DataMongodb_PropertiesDat, "3T.data-man-mongodb.properties" },
        { MongoChefPro_PropertiesDat, "3T.mongochef-pro.properties" },
        { MongoChefEnt_PropertiesDat, "3T.mongochef-enterprise.properties" }
    };

    // Extract zipFile and find the value of "anonymousID" field in propFile
    QString extractAnonymousIDFromZip(QString const& zipFile, QString const& propfile);

    // Extract "anonymousID" from a config file
    QString extractAnonymousID(QString const& configFile);

    /**
        * @brief Version of schema
    */
    const QString SchemaVersion = "2.0";

    const auto CONFIG_FILE_0_8_5 {
        QString("%1/.config/robomongo/robomongo.json").arg(QDir::homePath())
    };
    const auto CONFIG_FILE_1_0_RC1 {
        QString("%1/.config/robomongo/1.0/robomongo.json").arg(QDir::homePath())
    };
    const auto CONFIG_FILE_1_1_0_BETA {
        QString("%1/.3T/robomongo/1.1.0-Beta/robomongo.json").arg(QDir::homePath())
    };

    /**
    * @brief Robomongo config. files of old versions
    */
    // Important: In order to import connections from a version, config. file path must
    //            be defined and placed into the vector initializer list below in order.
    std::vector<QString> const SettingsManager::_configFilesOfOldVersions
    {
        QString("%1/.3T/robo-3t/1.4.3/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_4_3
        QString("%1/.3T/robo-3t/1.4.2/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_4_2
        QString("%1/.3T/robo-3t/1.4.1/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_4_1
        QString("%1/.3T/robo-3t/1.4.0/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_4_0
        QString("%1/.3T/robo-3t/1.3.1/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_3_1
        QString("%1/.3T/robo-3t/1.3.0/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_3_0_BETA
        QString("%1/.3T/robo-3t/1.2.1/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_2_1
        QString("%1/.3T/robo-3t/1.2.0/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_2_0_BETA
        QString("%1/.3T/robo-3t/1.1.1/robo3t.json").arg(QDir::homePath()), // CONFIG_FILE_1_1_1
        CONFIG_FILE_1_1_0_BETA,                                            // CONFIG_FILE_1_1_0_BETA 
        QString("%1/.3T/robomongo/1.0.0/robomongo.json").arg(QDir::homePath()),   // CONFIG_FILE_1_0_0     
        CONFIG_FILE_1_0_RC1,                                               // CONFIG_FILE_1_0_RC1
        QString("%1/.config/robomongo/0.9/robomongo.json").arg(QDir::homePath()), // CONFIG_FILE_0_9
        CONFIG_FILE_0_8_5                                                  // CONFIG_FILE_0_8_5
    };

    std::vector<ConnectionSettings*>  SettingsManager::_connections;
    QList<ConnectionGroup> SettingsManager::_groups;
    
    /**
     * Creates SettingsManager for config file in default location
     * ~/.config/robomongo/robomongo.json
     */
    SettingsManager::SettingsManager() :
        _version(SchemaVersion),
        _uuidEncoding(DefaultEncoding),
        _timeZone(Utc),
        _viewMode(Robomongo::Tree),
        _autocompletionMode(AutocompleteAll),
        _minimizeToTray(false),
        _lineNumbers(false),
        _disableConnectionShortcuts(false),
        _batchSize(50),
        _textFontFamily(""),
        _textFontPointSize(-1),
        _mongoTimeoutSec(10),
        _shellTimeoutSec(15),
        _imported(false)        
    {
        if (!QDir().mkpath(configDirectory()))
            LOG_MSG("ERROR: Could not create settings path: " + configDirectory(), mongo::logger::LogSeverity::Error());

        RoboCrypt::initKey();

        bool const encrypted = masterPasswordEnabled();
        if (!load()) {
            if (encrypted) {
                // The vault could not be decrypted: never overwrite it with an
                // empty catalog.
                LOG_MSG("ERROR: the settings vault could not be read",
                        mongo::logger::LogSeverity::Error());
            } else {
                save();     // create empty settings file
                load();     // try loading again for the purpose of import from previous Robomongo versions
            }
        }

        LOG_MSG("SettingsManager initialized in " + configFilePath(), mongo::logger::LogSeverity::Info(), false);
    }

    SettingsManager::~SettingsManager()
    {
        std::for_each(_connections.begin(), _connections.end(), stdutils::default_delete<ConnectionSettings *>());
    }

    /**
     * Load settings from config file.
     * @return true if success, false otherwise
     */
    bool SettingsManager::load()
    {
        QByteArray data;

        if (masterPasswordEnabled()) {
            // Decrypted by the unlock step in main() and handed over in memory.
            data = VaultSession::instance().settingsPlaintext();
            if (data.isEmpty())
                return false;
        } else {
            if (!QFile::exists(configFilePath()))
                return false;

            QFile f(configFilePath());
            if (!f.open(QIODevice::ReadOnly))
                return false;

            data = f.readAll();
        }

        bool ok;
        QJson::Parser parser;
        QVariantMap map = parser.parse(data, &ok).toMap();
        if (!ok)
            return false;

        loadFromMap(map);

        return true;
    }

    /**
     * Saves all settings to config file.
     * @return true if success, false otherwise
     */
    QByteArray SettingsManager::serialize() const
    {
        QVariantMap const& map = convertToMap();

        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);

        bool ok;
        QJson::Serializer s;
        s.setIndentMode(QJson::IndentFull);
        s.serialize(map, &buffer, &ok);
        buffer.close();

        return ok ? buffer.data() : QByteArray();
    }

    bool SettingsManager::save()
    {
        QByteArray const data = serialize();
        if (data.isEmpty()) {
            LOG_MSG("ERROR: could not serialize the settings", mongo::logger::LogSeverity::Error());
            return false;
        }

        if (!masterPasswordEnabled()) {
            QFile f(configFilePath());
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                LOG_MSG("ERROR: Could not write settings to: " + configFilePath(),
                        mongo::logger::LogSeverity::Error());
                return false;
            }

            f.write(data);
            f.close();
            LOG_MSG("Settings saved to: " + configFilePath(), mongo::logger::LogSeverity::Info());
            return true;
        }

        return writeVault();
    }

    bool SettingsManager::writeVault(QString *error)
    {
        QByteArray const data = serialize();
        if (data.isEmpty()) {
            if (error)
                *error = QObject::tr("Could not serialize the settings.");
            LOG_MSG("ERROR: could not serialize the settings", mongo::logger::LogSeverity::Error());
            return false;
        }

        QByteArray const key = VaultSession::instance().key();
        if (key.isEmpty()) {
            if (error)
                *error = QObject::tr("The vault is locked.");
            LOG_MSG("ERROR: the settings vault is locked, changes were not saved",
                    mongo::logger::LogSeverity::Error());
            return false;
        }

        QString cryptoError;
        QByteArray const envelope = vault::Vault::seal(key, VaultSession::instance().salt(),
                                                      data, vault::Vault::SettingsFormat, &cryptoError);
        if (envelope.isEmpty()) {
            if (error)
                *error = cryptoError;
            LOG_MSG("ERROR: could not encrypt the settings: " + QtUtils::toStdString(cryptoError),
                    mongo::logger::LogSeverity::Error());
            return false;
        }

        QFile vaultFile(SettingsPaths::vaultFile());
        if (!vaultFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = QObject::tr("Could not write %1").arg(SettingsPaths::vaultFile());
            LOG_MSG("ERROR: could not write the settings vault",
                    mongo::logger::LogSeverity::Error());
            return false;
        }

        vaultFile.write(envelope);
        vaultFile.close();
        SettingsPaths::hardenFile(SettingsPaths::vaultFile());

        // The plaintext catalog must not linger once the vault holds the content.
        QFile::remove(configFilePath());

        LOG_MSG("Settings saved to the encrypted vault", mongo::logger::LogSeverity::Info());
        return true;
    }

    void SettingsManager::addCacheData(QString const& key, QVariant const& value)
    {
        _cacheData.insert(key, value);
    }

    QVariant SettingsManager::cacheData(QString const& key) const
    {
        return _cacheData.value(key);
    }

    void SettingsManager::setAutoLockMinutes(int minutes)
    {
        if (minutes < 0)
            minutes = 0;
        if (minutes > 24 * 60)
            minutes = 24 * 60;
        _autoLockMinutes = minutes;
    }

    bool SettingsManager::enableMasterPassword(const QByteArray &key, QString *error)
    {
        return enableMasterPassword(key, vault::Vault::randomBytes(vault::Vault::SaltLength), error);
    }

    bool SettingsManager::enableMasterPassword(const QByteArray &key, const QByteArray &salt,
                                               QString *error)
    {
        if (key.size() != vault::Vault::KeyLength) {
            if (error)
                *error = QObject::tr("Invalid master key.");
            return false;
        }

        VaultSession::instance().setUnlockedKey(key, salt);
        _masterPasswordPromptSkipped = false;

        // A plain shell script becomes encrypted with the new master key.
        ShellRc::syncWithVault();

        // writeVault() is used directly: save() decides between plaintext and
        // vault by looking at the existing files, and the vault does not exist yet.
        if (!writeVault(error))
            return false;

        return true;
    }

    bool SettingsManager::changeMasterPassword(const QByteArray &newKey, QString *error)
    {
        if (newKey.size() != vault::Vault::KeyLength) {
            if (error)
                *error = QObject::tr("Invalid master key.");
            return false;
        }

        VaultSession::instance().setUnlockedKey(newKey, VaultSession::instance().salt());
        return writeVault(error);
    }

    bool SettingsManager::disableMasterPassword(QString *error)
    {
        // Keep the shell script readable: it is about to lose its encryption key.
        QByteArray const shellScript = ShellRc::read(nullptr);

        QByteArray const data = serialize();
        if (data.isEmpty()) {
            if (error)
                *error = QObject::tr("Could not serialize the settings.");
            return false;
        }

        QFile json(configFilePath());
        if (!json.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error)
                *error = QObject::tr("Could not write %1").arg(configFilePath());
            return false;
        }

        json.write(data);
        json.close();

        QFile::remove(SettingsPaths::vaultFile());
        VaultSession::instance().forget();

        if (!shellScript.isEmpty())
            ShellRc::write(shellScript, nullptr);

        return true;
    }

    void SettingsManager::replaceConnection(ConnectionSettings *existing, ConnectionSettings *replacement)
    {
        for (std::size_t i = 0; i < _connections.size(); ++i) {
            if (_connections[i] == existing) {
                delete existing;
                _connections[i] = replacement;
                return;
            }
        }
    }

    void SettingsManager::setAiApiKey(QString const& apiKey)
    {
        QString const trimmed = apiKey.trimmed();
        _aiApiKeyEncrypted = trimmed.isEmpty()
            ? QString()
            : QString::fromStdString(RoboCrypt::encrypt(QtUtils::toStdString(trimmed)));
    }

    QString SettingsManager::aiApiKey() const
    {
        if (_aiApiKeyEncrypted.isEmpty())
            return QString();

        try {
            return QString::fromStdString(
                RoboCrypt::decrypt(QtUtils::toStdString(_aiApiKeyEncrypted)));
        }
        catch (...) {
            return QString();
        }
    }

    void SettingsManager::setAiTemperature(double temperature)
    {
        if (temperature < 0.0)
            temperature = 0.0;
        if (temperature > 2.0)
            temperature = 2.0;
        _aiTemperature = temperature;
    }

    void SettingsManager::setAiSampleSize(int sampleSize)
    {
        if (sampleSize < 1)
            sampleSize = 1;
        if (sampleSize > 200)
            sampleSize = 200;
        _aiSampleSize = sampleSize;
    }

    void SettingsManager::setAiMaxContextFields(int maxFields)
    {
        if (maxFields < 10)
            maxFields = 10;
        if (maxFields > 500)
            maxFields = 500;
        _aiMaxContextFields = maxFields;
    }

    /**
     * Load settings from the map. Existings settings will be overwritten.
     */
    void SettingsManager::loadFromMap(QVariantMap &map)
    {
        // 1. Load version
        _version = map.value("version").toString();

        // 2. Load UUID encoding
        int encoding = map.value("uuidEncoding").toInt();
        if (encoding > 3 || encoding < 0)
            encoding = 0;

        _uuidEncoding = (UUIDEncoding)encoding;


        // 3. Load view mode
        if (map.contains("viewMode")) {
            int viewMode = map.value("viewMode").toInt();
            if (viewMode > 2 || viewMode < 0)
                viewMode = Custom; // Default View Mode
            _viewMode = (ViewMode)viewMode;
        }
        else {
            _viewMode = Custom; // Default View Mode
        }

        _autoExpand = map.contains("autoExpand") ? map.value("autoExpand").toBool() : true;
        _autoExec = map.contains("autoExec") ? map.value("autoExec").toBool() : true;
        _minimizeToTray = map.contains("minimizeToTray") ? map.value("minimizeToTray").toBool() : false;
        _lineNumbers = map.contains("lineNumbers") ? map.value("lineNumbers").toBool() : false;
        _imported = map.contains("imported") ? map.value("imported").toBool() : false;
        _programExitedNormally = map.contains("programExitedNormally") ? 
                                 map.value("programExitedNormally").toBool() : true;

        _disableHttpsFeatures = map.contains("disableHttpsFeatures") ? 
                                map.value("disableHttpsFeatures").toBool() : false;

        _debugMode = map.contains("debugMode") ? map.value("debugMode").toBool() : false;

        // 4. Load TimeZone
        int timeZone = map.value("timeZone").toInt();
        if (timeZone > 1 || timeZone < 0)
            timeZone = 0;

        _timeZone = (SupportedTimes)timeZone;
        _disableConnectionShortcuts = map.value("disableConnectionShortcuts").toBool();
        
        if (map.contains("acceptedEulaVersions")) 
            _acceptedEulaVersions = map.value("acceptedEulaVersions").toStringList().toSet();
        
        if (map.contains("dbVersionsConnected"))
            _dbVersionsConnected = map.value("dbVersionsConnected").toStringList().toSet();
        
        // Load anonymousID
        _anonymousID = getOrCreateAnonymousID(map);

        // Load AutocompletionMode
        if (map.contains("autocompletionMode")) {
            int autocompletionMode = map.value("autocompletionMode").toInt();
            if (autocompletionMode < 0 || autocompletionMode > 2)
                autocompletionMode = AutocompleteAll; // Default Mode
            _autocompletionMode = (AutocompletionMode)autocompletionMode;
        }
        else {
            _autocompletionMode = AutocompleteAll; // Default Mode
        }

        // Load Batch Size
        _batchSize = map.value("batchSize").toInt();
        if (_batchSize == 0)
            _batchSize = 50;

        if (map.contains("checkForUpdates"))
            _checkForUpdates = map.value("checkForUpdates").toBool();

        _currentStyle = map.value("style").toString();
        if (_currentStyle.isEmpty()) {
            _currentStyle = AppStyle::StyleName;
        }

        // Load font information
        _textFontFamily = map.value("textFontFamily").toString();
        _textFontPointSize = map.value("textFontPointSize").toInt();

        if (map.contains("mongoTimeoutSec")) {
            _mongoTimeoutSec = map.value("mongoTimeoutSec").toInt();
        }

        if (map.contains("shellTimeoutSec")) {
            _shellTimeoutSec = map.value("shellTimeoutSec").toInt();
        }

        // 4b. Load connection groups
        _groups.clear();
        for (auto const &groupValue : map.value("connectionGroups").toList())
            _groups.append(ConnectionGroup::fromVariant(groupValue.toMap()));

        // 5. Load connections
        _connections.clear();

        QVariantList const& list = map.value("connections").toList();
        for (auto const& conn : list) {
            auto connSettings = new ConnectionSettings(false);
            connSettings->fromVariant(conn.toMap());
            addConnection(connSettings);
        }

        _toolbars = map.value("toolbars").toMap();
        ToolbarSettingsContainerType::const_iterator it = _toolbars.find("connect");
        if (_toolbars.end() == it)
            _toolbars["connect"] = true;

        it = _toolbars.find("open_save");
        if (_toolbars.end() == it)
            _toolbars["open_save"] = true;

        it = _toolbars.find("exec");
        if (_toolbars.end() == it)
            _toolbars["exec"] = true;

        it = _toolbars.find("explorer");
        if (_toolbars.end() == it)
            _toolbars["explorer"] = true;

        it = _toolbars.find("logs");
        if (_toolbars.end() == it)
            _toolbars["logs"] = false;

        _cacheData = map.value("cacheData").toMap();

        // AI assistant settings
        _aiEnabled = map.value("aiEnabled").toBool();
        _aiApiKeyEncrypted = map.value("aiApiKeyEncrypted").toString();
        _aiModel = map.value("aiModel").toString();
        if (map.contains("aiTemperature"))
            setAiTemperature(map.value("aiTemperature").toDouble());
        _aiIncludeSampleValues = map.value("aiIncludeSampleValues").toBool();
        if (map.contains("aiSampleSize"))
            setAiSampleSize(map.value("aiSampleSize").toInt());
        if (map.contains("aiMaxContextFields"))
            setAiMaxContextFields(map.value("aiMaxContextFields").toInt());
        if (map.contains("aiStreaming"))
            _aiStreaming = map.value("aiStreaming").toBool();
        if (map.contains("aiReasoning"))
            _aiReasoning = map.value("aiReasoning").toBool();

        // Time zones: an empty list means "seed with the machine zone" and an
        // empty id means "the machine zone", so upgrades keep working.
        _timeZoneOptions = map.value("timeZoneOptions").toStringList();
        _timeZoneId = map.value("timeZoneId").toString();
        if (_timeZoneOptions.isEmpty() || _timeZoneId.isEmpty()) {
            QString const system = DateDisplay::systemZoneId();
            if (_timeZoneOptions.isEmpty() && !system.isEmpty())
                _timeZoneOptions = DateDisplay::defaultZoneOptions();
            if (_timeZoneId.isEmpty())
                _timeZoneId = system;
        }

        if (map.contains("autoLockMinutes"))
            setAutoLockMinutes(map.value("autoLockMinutes").toInt());
        _masterPasswordPromptSkipped = map.value("masterPasswordPromptSkipped").toBool();
        _shellScriptImportAsked = map.value("shellScriptImportAsked").toBool();


        // Load connection settings from previous versions of Robomongo
        importFromOldVersion();
    }

    /**
     * Save all settings to map.
     */
    QVariantMap SettingsManager::convertToMap() const
    {
        QVariantMap map;

        // 1. Save schema version
        map.insert("version", SchemaVersion);

        // 2. Save UUID encoding
        map.insert("uuidEncoding", _uuidEncoding);

        // 3. Save TimeZone encoding
        map.insert("timeZone", _timeZone);

        // 4. Save view mode
        map.insert("viewMode", _viewMode);
        map.insert("autoExpand", _autoExpand);
        map.insert("lineNumbers", _lineNumbers);

        // 5. Save Autocompletion mode
        map.insert("autocompletionMode", _autocompletionMode);

        // 6. Save loadInitJs

        // 7. Save disableConnectionShortcuts
        map.insert("disableConnectionShortcuts", _disableConnectionShortcuts);
        
        // 8. Save acceptedEulaVersions array
        QJsonArray arr;
        for (auto const& str : _acceptedEulaVersions)
            arr.push_back(str);

        map.insert("acceptedEulaVersions", arr.toVariantList());

        // x. Save unique set of db versions connected
        QJsonArray dbVersionsArr;
        for (auto const& version : _dbVersionsConnected)
            dbVersionsArr.push_back(version);

        map.insert("dbVersionsConnected", dbVersionsArr.toVariantList());

        // 9. Save batchSize
        map.insert("batchSize", _batchSize);
        map.insert("checkForUpdates", _checkForUpdates);
        map.insert("mongoTimeoutSec", _mongoTimeoutSec);
        map.insert("shellTimeoutSec", _shellTimeoutSec);

        // 10. Save style
        map.insert("style", _currentStyle);

        // 11. Save font information
        map.insert("textFontFamily", _textFontFamily);
        map.insert("textFontPointSize", _textFontPointSize);

        // 12. Save connections
        QVariantList list;
        for (auto const conn : _connections) 
            list.append(conn->toVariant().toMap());

        map.insert("connections", list);

        // 12b. Save connection groups
        QVariantList groupList;
        for (auto const &group : _groups)
            groupList.append(group.toVariant());
        map.insert("connectionGroups", groupList);

        map.insert("autoExec", _autoExec);
        map.insert("minimizeToTray", _minimizeToTray);
        map.insert("toolbars", _toolbars);
        map.insert("imported", _imported);
        map.insert("anonymousID", _anonymousID);
        map.insert("cacheData", _cacheData);
        map.insert("programExitedNormally", _programExitedNormally);
        map.insert("disableHttpsFeatures", _disableHttpsFeatures);
        map.insert("debugMode", _debugMode);

        // AI assistant settings. The API key is stored encrypted.
        map.insert("aiEnabled", _aiEnabled);
        map.insert("aiApiKeyEncrypted", _aiApiKeyEncrypted);
        map.insert("aiModel", _aiModel);
        map.insert("aiTemperature", _aiTemperature);
        map.insert("aiIncludeSampleValues", _aiIncludeSampleValues);
        map.insert("aiSampleSize", _aiSampleSize);
        map.insert("aiMaxContextFields", _aiMaxContextFields);
        map.insert("aiStreaming", _aiStreaming);
        map.insert("aiReasoning", _aiReasoning);
        map.insert("autoLockMinutes", _autoLockMinutes);
        map.insert("timeZoneOptions", _timeZoneOptions);
        map.insert("timeZoneId", _timeZoneId);
        map.insert("masterPasswordPromptSkipped", _masterPasswordPromptSkipped);
        map.insert("shellScriptImportAsked", _shellScriptImportAsked);
        
        return map;
    }

    QString SettingsManager::getOrCreateAnonymousID(QVariantMap const& map) const
    {
        QString anonymousID = "";

        // If anonymousID has never been created or is empty, create a new one. Otherwise load the existing.
        if (map.contains("anonymousID")) {
            QUuid id = map.value("anonymousID").toString();
            if (!id.isNull())
                anonymousID = id.toString();
        }

        // Search and import "anonymousID" from other Studio 3T config files
        for (auto const& zipFileAndConfigFile : S_3T_ZipFile_And_ConfigFile_List) {
            if (!anonymousID.isEmpty())
                break;

            QUuid const& id = extractAnonymousIDFromZip(zipFileAndConfigFile.first, zipFileAndConfigFile.second);
            if (!id.isNull())
                anonymousID = id.toString();
        }
                 
        // Search and import "anonymousID" from other Robo 3T old config files starting from latest
        for (auto const& oldConfigFile : _configFilesOfOldVersions) {         
            if (!anonymousID.isEmpty())
                break;

            // Don't import from 1.1-Beta due to a problem where Beta might have redundantly created new UUID 
            if (oldConfigFile == CONFIG_FILE_1_1_0_BETA)
                continue;

            // Stop searching in 1_0_RC1 or older versions, "anonymousID" is introduced in version 1.0
            if (oldConfigFile == CONFIG_FILE_1_0_RC1)
                break;

            anonymousID = extractAnonymousID(oldConfigFile);
        }

        // Search and import "anonymousID" from any other (ideally newer version) Robo 3T config files 
        if (anonymousID.isEmpty()) {
            auto const dir1 = QString("%1/.3T/robo-3t").arg(QDir::homePath());
            QDirIterator iter1 { dir1, QStringList() << "robo*.json", QDir::Files, 
                                 QDirIterator::Subdirectories };
            while (iter1.hasNext()) {
                anonymousID = extractAnonymousID(iter1.next());
                if (!anonymousID.isEmpty())
                    break;
            }

            if (anonymousID.isEmpty()) {
                auto const dir2 = QString("%1/.3T/robomongo").arg(QDir::homePath());
                QDirIterator iter2 { dir2, QStringList() << "robo*.json", QDir::Files, 
                                     QDirIterator::Subdirectories };
                while (iter2.hasNext()) {
                    anonymousID = extractAnonymousID(iter2.next());
                    if (!anonymousID.isEmpty())
                        break;
                }
            }
        }

        // Couldn't find/import any, create a new anonymousID
        if (anonymousID.isEmpty())
            anonymousID = QUuid::createUuid().toString();

        anonymousID.remove('{');
        anonymousID.remove('}');

        return anonymousID;
    }

    /**
     * Adds connection to the end of list and set it's uniqueID
     */
    void SettingsManager::addConnection(ConnectionSettings *connection)
    {
        _connections.push_back(connection);
    }

    /**
     * Removes connection by index
     */
    void SettingsManager::removeConnection(ConnectionSettings *connection)
    {
        ConnectionSettingsContainerType::iterator it = std::find(_connections.begin(), _connections.end(), connection);
        if (it != _connections.end()) {
            _connections.erase(it);
            delete connection;
        }
    }

    ConnectionGroup *SettingsManager::findGroup(const QString &uuid)
    {
        for (auto &group : _groups) {
            if (group.uuid() == uuid)
                return &group;
        }
        return nullptr;
    }

    void SettingsManager::addGroup(const ConnectionGroup &group)
    {
        ConnectionGroup copy(group);
        if (copy.uuid().isEmpty())
            copy.setUuid(QUuid::createUuid().toString());
        _groups.append(copy);
    }

    void SettingsManager::removeGroup(const QString &uuid)
    {
        ConnectionGroup const *group = findGroup(uuid);
        if (!group)
            return;

        QString const parentUuid = group->parentUuid();

        // Highest order currently used by the destination parent.
        int maxOrder = -1;
        for (auto *connection : _connections) {
            if (connection->groupUuid() == parentUuid)
                maxOrder = std::max(maxOrder, connection->order());
        }
        for (auto const &sibling : _groups) {
            if (sibling.parentUuid() == parentUuid)
                maxOrder = std::max(maxOrder, sibling.order());
        }

        // Promote connections, keeping their relative order, after the existing
        // siblings. Connections are never deleted with the group.
        QList<ConnectionSettings *> promotedConnections;
        for (auto *connection : _connections) {
            if (connection->groupUuid() == uuid)
                promotedConnections.append(connection);
        }
        std::stable_sort(promotedConnections.begin(), promotedConnections.end(),
            [](ConnectionSettings *a, ConnectionSettings *b) { return a->order() < b->order(); });
        for (auto *connection : promotedConnections) {
            connection->setGroupUuid(parentUuid);
            connection->setOrder(++maxOrder);
        }

        // Promote child groups, keeping their relative order.
        QList<QString> promotedGroups;
        for (auto const &child : _groups) {
            if (child.parentUuid() == uuid)
                promotedGroups.append(child.uuid());
        }
        std::stable_sort(promotedGroups.begin(), promotedGroups.end(),
            [](const QString &a, const QString &b) {
                ConnectionGroup const *ga = SettingsManager::findGroup(a);
                ConnectionGroup const *gb = SettingsManager::findGroup(b);
                return ga && gb && ga->order() < gb->order();
            });
        for (auto const &childUuid : promotedGroups) {
            if (ConnectionGroup *child = findGroup(childUuid)) {
                child->setParentUuid(parentUuid);
                child->setOrder(++maxOrder);
            }
        }

        for (int i = 0; i < _groups.size(); ++i) {
            if (_groups.at(i).uuid() == uuid) {
                _groups.removeAt(i);
                break;
            }
        }
    }

    void SettingsManager::renameGroup(const QString &uuid, const QString &name)
    {
        if (auto *group = findGroup(uuid))
            group->setName(name);
    }

    void SettingsManager::moveGroup(const QString &uuid, const QString &parentUuid, int order)
    {
        if (auto *group = findGroup(uuid)) {
            group->setParentUuid(parentUuid);
            group->setOrder(order);
        }
    }

    void SettingsManager::setGroupOrder(const QString &uuid, int order)
    {
        if (auto *group = findGroup(uuid))
            group->setOrder(order);
    }

    bool SettingsManager::isGroupDescendant(const QString &groupUuid, const QString &possibleAncestorUuid)
    {
        QSet<QString> visited;
        QString current = groupUuid;
        while (!current.isEmpty() && !visited.contains(current)) {
            if (current == possibleAncestorUuid)
                return true;

            visited.insert(current);

            ConnectionGroup const *group = findGroup(current);
            if (!group)
                break;

            current = group->parentUuid();
        }
        return false;
    }

    QString SettingsManager::groupPath(const QString &groupUuid)
    {
        QStringList parts;
        QSet<QString> visited;
        QString current = groupUuid;

        while (!current.isEmpty() && !visited.contains(current)) {
            visited.insert(current);
            ConnectionGroup const *group = findGroup(current);
            if (!group)
                break;

            parts.prepend(group->name());
            current = group->parentUuid();
        }

        return parts.join(QStringLiteral(" > "));
    }

    SettingsManager::ConnectionSettingsContainerType SettingsManager::connectionsInTreeOrder()
    {
        struct Node
        {
            bool isGroup = false;
            QString uuid;
            int order = 0;
            int index = 0;
        };

        ConnectionSettingsContainerType result;

        QHash<QString, ConnectionSettings *> connectionByUuid;
        for (auto *connection : _connections)
            connectionByUuid.insert(connection->uuid(), connection);

        QSet<QString> visited;

        std::function<void(const QString &)> appendLevel =
            [&](const QString &parentUuid) {
                QList<Node> nodes;

                int index = 0;
                for (auto *connection : _connections) {
                    QString const groupUuid = connection->groupUuid();
                    bool const inParent = parentUuid.isEmpty()
                        ? (groupUuid.isEmpty() || !findGroup(groupUuid))
                        : (groupUuid == parentUuid);
                    if (inParent)
                        nodes.append({false, connection->uuid(), connection->order(), index});
                    ++index;
                }

                index = 0;
                for (auto const &group : _groups) {
                    bool const inParent = parentUuid.isEmpty()
                        ? (group.parentUuid().isEmpty() || !findGroup(group.parentUuid()))
                        : (group.parentUuid() == parentUuid);
                    if (inParent)
                        nodes.append({true, group.uuid(), group.order(), index});
                    ++index;
                }

                std::stable_sort(nodes.begin(), nodes.end(),
                    [](const Node &a, const Node &b) {
                        if (a.order != b.order)
                            return a.order < b.order;
                        if (a.isGroup != b.isGroup)
                            return !a.isGroup;
                        return a.index < b.index;
                    });

                for (auto const &node : nodes) {
                    if (!node.isGroup) {
                        if (ConnectionSettings *connection = connectionByUuid.value(node.uuid))
                            result.push_back(connection);
                    }
                    else if (!visited.contains(node.uuid)) {
                        visited.insert(node.uuid);
                        appendLevel(node.uuid);
                    }
                }
            };

        appendLevel(QString());
        return result;
    }

    ConnectionSettings* SettingsManager::getConnectionSettingsByUuid(QString const& uuid) const
    {
        for (auto const connSettings : _connections){
            if (connSettings->uuid() == uuid)
                return connSettings;
        }

        LOG_MSG("Failed to find connection settings object by UUID.", mongo::logger::LogSeverity::Warning());
        return nullptr;
    }

    ConnectionSettings* SettingsManager::getConnectionSettingsByUuid(std::string const& uuid) const
    {
        return getConnectionSettingsByUuid(QString::fromStdString(uuid));
    }

    void SettingsManager::setCurrentStyle(const QString& style)
    {
        _currentStyle = style;
    }

    void SettingsManager::setTextFontFamily(const QString& fontFamily)
    {
        _textFontFamily = fontFamily;
    }

    void SettingsManager::setTextFontPointSize(int pointSize) {
        _textFontPointSize = pointSize > 0 ? pointSize : -1;
    }

    void SettingsManager::reorderConnections(const ConnectionSettingsContainerType &connections)
    {
        _connections = connections;
    }

    void SettingsManager::setToolbarSettings(const QString toolbarName, const bool visible)
    {
        _toolbars[toolbarName] = visible;
    }

    void SettingsManager::importFromOldVersion()
    {
        if (_imported)
            return;

        // Import only from the latest version
        for (auto const& configFile : _configFilesOfOldVersions) {
            if (QFile::exists(configFile)) {
                importFromFile(configFile);
                setImported(true);
                return;
            }
        }
    }

    bool SettingsManager::importConnectionsFrom_0_8_5()
    {
        // Load old configuration file (used till version 0.8.5)

        if (!QFile::exists(CONFIG_FILE_0_8_5))
            return false;

        QFile oldConfigFile(CONFIG_FILE_0_8_5);
        if (!oldConfigFile.open(QIODevice::ReadOnly))
            return false;

        bool ok;
        QJson::Parser parser;
        QVariantMap vmap = parser.parse(oldConfigFile.readAll(), &ok).toMap();
        if (!ok)
            return false;

        QVariantList vconns = vmap.value("connections").toList();
        for (QVariantList::iterator itconn = vconns.begin(); itconn != vconns.end(); ++itconn)
        {
            QVariantMap vconn = (*itconn).toMap();

            auto conn = new ConnectionSettings(false);
            conn->setImported(true);
            conn->setConnectionName(QtUtils::toStdString(vconn.value("connectionName").toString()));
            conn->setServerHost(QtUtils::toStdString(vconn.value("serverHost").toString().left(300)));
            conn->setServerPort(vconn.value("serverPort").toInt());
            conn->setDefaultDatabase(QtUtils::toStdString(vconn.value("defaultDatabase").toString()));

            // SSH settings
            if (vconn.contains("sshAuthMethod")) {
                SshSettings *ssh = conn->sshSettings();
                ssh->setHost(QtUtils::toStdString(vconn.value("sshHost").toString()));
                ssh->setUserName(QtUtils::toStdString(vconn.value("sshUserName").toString()));
                ssh->setPort(vconn.value("sshPort").toInt());
                ssh->setUserPassword(QtUtils::toStdString(vconn.value("sshUserPassword").toString()));
                ssh->setPublicKeyFile(QtUtils::toStdString(vconn.value("sshPublicKey").toString()));
                ssh->setPrivateKeyFile(QtUtils::toStdString(vconn.value("sshPrivateKey").toString()));
                ssh->setPassphrase(QtUtils::toStdString(vconn.value("sshPassphrase").toString()));

                int const auth = vconn.value("sshAuthMethod").toInt();
                ssh->setEnabled(auth == 1 || auth == 2);
                ssh->setAuthMethod(auth == 2 ? "publickey" : "password");
            }

            // SSL settings
            if (vconn.contains("sshEnabled")) {
                SslSettings *ssl = conn->sslSettings();
                ssl->enableSSL(vconn.value("enabled").toBool());
                ssl->setPemKeyFile(QtUtils::toStdString(vconn.value("sslPemKeyFile").toString()));
            }

            // Credentials
            QVariantList vcreds = vconn.value("credentials").toList();
            for (QVariantList::const_iterator itcred = vcreds.begin(); itcred != vcreds.end(); ++itcred) {
                QVariantMap vcred = (*itcred).toMap();

                auto cred = new CredentialSettings();
                cred->setUserName(vcred.value("userName").toString().toStdString());
                cred->setUserPassword(vcred.value("userPassword").toString().toStdString());
                cred->setDatabaseName(vcred.value("databaseName").toString().toStdString());
                cred->setMechanism("MONGODB-CR");
                cred->setUseManuallyVisibleDbs(vcred.value("useManuallyVisibleDbs").toBool());
                cred->setManuallyVisibleDbs(vcred.value("manuallyVisibleDbs").toString().toStdString());
                cred->setEnabled(vcred.value("enabled").toBool());

                conn->addCredential(cred);
            }

            // Check that we didn't have similar connection
            bool matched = false;
            for (std::vector<ConnectionSettings*>::const_iterator it = _connections.begin(); it != _connections.end(); ++it) {
                ConnectionSettings *econn = *it;    // Existing connection

                if (conn->serverPort() != econn->serverPort() ||
                    conn->serverHost() != econn->serverHost() ||
                    conn->defaultDatabase() != econn->defaultDatabase())
                    continue;

                CredentialSettings *cred = conn->primaryCredential();
                CredentialSettings *ecred = econn->primaryCredential();
                if (cred->databaseName() != ecred->databaseName() ||
                    cred->userName() != ecred->userName() ||
                    cred->userPassword() != ecred->userPassword() ||
                    cred->enabled() != ecred->enabled())
                    continue;

                SshSettings *ssh = conn->sshSettings();
                SshSettings *essh = econn->sshSettings();
                if (ssh->enabled() != essh->enabled() ||
                    ssh->port() != essh->port() ||
                    ssh->host() != essh->host() ||
                    ssh->privateKeyFile() != essh->privateKeyFile() ||
                    ssh->userPassword() != essh->userPassword() ||
                    ssh->userName() != essh->userName())
                    continue;

                matched = true;
                break;
            }

            // Import connection only if we didn't find similar one
            if (!matched)
                addConnection(conn);
        }

        return true;
    }

    bool SettingsManager::importFromFile(QString const& oldConfigFilePath)
    {
        if (oldConfigFilePath == CONFIG_FILE_0_8_5) {
            importConnectionsFrom_0_8_5();
            return true;
        }

        if (!QFile::exists(oldConfigFilePath))
            return false;

        QFile oldConfigFile(oldConfigFilePath);
        if (!oldConfigFile.open(QIODevice::ReadOnly))
            return false;

        bool ok;
        QJson::Parser parser;
        QVariantMap vmap = parser.parse(oldConfigFile.readAll(), &ok).toMap();
        if (!ok)
            return false;

        //// Import keys
        _autoExpand      = vmap.value("autoExpand").toBool();
        _lineNumbers     = vmap.value("lineNumbers").toBool();
        _debugMode       = vmap.value("debugMode").toBool();
        _shellTimeoutSec = vmap.value("shellTimeoutSec").toInt();
        
        //// Import connections
        for (auto const& vcon : vmap.value("connections").toList()) {
            QVariantMap const& vconn = vcon.toMap();
            auto connSettings = new ConnectionSettings(false);
            connSettings->fromVariant(vconn);
            connSettings->setImported(true);
            addConnection(connSettings);
        }

        return true;
    }

    int SettingsManager::importedConnectionsCount() {
        return (std::count_if(_connections.cbegin(), _connections.cend(), 
            [](auto conn) { return conn->imported(); }
        ));
    }

    QString extractAnonymousIDFromZip(QString const& zipFile, QString const& propfile)
    {
        QZipReader zipReader(zipFile);
        if (!zipReader.exists() || !zipReader.isReadable()) 
            return QString("");       

        QXmlStreamReader reader(zipReader.fileData(propfile));
        while (!reader.atEnd()) {
            reader.readNext();
            if (reader.text().toString() == "AnonymousID") {
                reader.readNext();
                reader.readNext();
                reader.readNext();
                reader.readNext();
                return reader.text().toString();
            }
        }

        return QString("");
    }

    QString extractAnonymousID(QString const& configFilePath)
    {
        if (!QFile::exists(configFilePath))
            return QString("");

        QFile oldConfigFile(configFilePath);
        if (!oldConfigFile.open(QIODevice::ReadOnly))
            return QString("");

        bool ok = false;
        QJson::Parser parser;
        QVariantMap const& map = parser.parse(oldConfigFile.readAll(), &ok).toMap();
        if (!ok)
            return QString("");

        QString anonymousID;
        if (map.contains("anonymousID")) {
            QUuid const& id = map.value("anonymousID").toString();
            if (!id.isNull())
                anonymousID = id.toString();
        }

        anonymousID.remove('{');
        anonymousID.remove('}');

        return anonymousID;
    }
}
