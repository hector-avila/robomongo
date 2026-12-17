#pragma once

#include <QByteArray>
#include <QString>

namespace Robomongo
{
    /**
     * @brief The Robo-specific shell startup script (`rc.js`).
     *
     * It lives in ~/.robomongo and is executed in every shell scope, so its
     * helpers are available in all query tabs of a connection.
     *
     * When a master password is configured the file is stored encrypted
     * (~/.robomongo/rc.js.enc, AES-256-GCM with a subkey of the master key), so
     * third parties cannot read or silently modify what the shell will run. With
     * no master password it is kept as plain text.
     *
     * The legacy ~/.robomongorc.js is still read as a fallback (never modified).
     */
    class ShellRc
    {
    public:
        /** File name shown to the user ("rc.js"). */
        static QString fileName();

        /** ~/.robomongo/rc.js */
        static QString plainPath();

        /** ~/.robomongo/rc.js.enc (used when a master password is set). */
        static QString encryptedPath();

        /** ~/.robomongorc.js (legacy, read only). */
        static QString legacyPath();

        /** ~/.mongorc.js (legacy, read only). */
        static QString mongorcPath();

        /**
         * @brief A legacy script that can be imported.
         */
        struct LegacyFile
        {
            QString path;
            QString name;
            int bytes = 0;
            int lines = 0;
            bool empty = true;      // no code (empty or comments only)
        };

        /**
         * @brief Legacy scripts found on this machine (never modified).
         */
        static QList<LegacyFile> legacyFiles();

        /**
         * @brief Builds the content to import: concatenates the given legacy files
         *        with a header per file, dropping shebangs/BOM lines and skipping
         *        duplicates (same content already present in 'current').
         */
        static QByteArray combineForImport(const QStringList &paths,
                                           const QByteArray &current = QByteArray());

        /** True when a script exists (encrypted, plain or legacy). */
        static bool exists();

        /** Restricts the stored script to the owner (0600), when it exists. */
        static void hardenExisting();

        /** True when the script is stored encrypted. */
        static bool isEncrypted();

        /**
         * @brief Returns the script content in plain text.
         *
         * Decrypts it when needed; falls back to the legacy file.
         */
        static QByteArray read(QString *error = nullptr);

        /**
         * @brief Stores the script, encrypting it when a master password is set.
         */
        static bool write(const QByteArray &content, QString *error = nullptr);

        /** Removes the stored script (both representations). */
        static bool remove(QString *error = nullptr);

        /**
         * @brief Aligns the on-disk representation with the current vault state:
         *        encrypts a plain script when a master password exists and
         *        decrypts it when it is removed.
         */
        static void syncWithVault();
    };
}
