#pragma once

#include <QString>

namespace Robomongo
{
    /**
     * @brief Central definition of the on-disk locations.
     *
     * Everything lives under ~/.robomongo. On first run, data is copied from the
     * legacy location (~/.3T/robo-3t/<version>/) without modifying it.
     */
    class SettingsPaths
    {
    public:
        struct MigrationResult
        {
            bool migrated = false;

            /** Legacy directory the data was copied from (empty when none). */
            QString sourceDirectory;

            /** True when a legacy master key was copied, so old passwords still work. */
            bool legacyKeyCopied = false;

            /** Files copied, for the informational dialog. */
            int connectionsApprox = 0;
            int conversations = 0;

            QString error;
        };

        /** ~/.robomongo */
        static QString home();

        /** Encrypted catalog (only when a master password is configured). */
        static QString vaultFile();

        /** Plaintext catalog, used when no master password is configured. */
        static QString jsonFile();

        /** Key file for the built-in credential obfuscation (no master password). */
        static QString keyFile();

        /** Saved AI conversations. */
        static QString conversationsDir();

        /** Autocompletion/thumbnail cache. */
        static QString cacheDir();

        /** Legacy locations, read only. */
        static QString legacyRoot();          // ~/.3T/robo-3t
        static QString legacyKeyFile();       // ~/.3T/robo-3t/robo3t.key

        /**
         * @brief Legacy data available for import (nothing is copied).
         */
        struct LegacyData
        {
            bool found = false;
            QString directory;          // ~/.3T/robo-3t/<version>
            QString version;
            int connectionsApprox = 0;
            int conversations = 0;
            bool hasKeyFile = false;
            QString error;
        };

        /**
         * @brief EULA versions already accepted, read from the catalog on disk
         *        without loading the settings (needed before the import step).
         *
         * With an encrypted vault we cannot know it here; the caller checks again
         * after unlocking.
         */
        static QStringList peekAcceptedEulaVersions();

        /**
         * @brief Looks for a legacy installation under ~/.3T (read only).
         */
        static LegacyData detectLegacy();

        /**
         * @brief Creates ~/.robomongo (and its subdirectories) if needed.
         *
         * The directory is restricted to the owner (0700).
         */
        static bool ensureHome(QString *error = nullptr);

        /**
         * @brief Restricts a sensitive file to its owner (0600). No-op on Windows.
         */
        static void hardenFile(const QString &path);

        /**
         * @brief Copies the detected legacy data into ~/.robomongo.
         *
         * The legacy tree is never modified.
         */
        static MigrationResult importLegacy(const LegacyData &legacy);

        /**
         * @brief True when a vault file exists (a master password is configured).
         */
        static bool hasVault();
    };
}
