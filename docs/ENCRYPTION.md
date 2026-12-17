# Encryption design

This document describes how robomongo protects the data it stores on disk: the
catalog with connections and credentials, the saved AI conversations, and the
connection backups produced by **Export**.

Everything below refers to the implementation in
`src/robomongo/core/vault/` and `src/robomongo/core/settings/SettingsPaths.cpp`.

## 1. What is stored where

```
~/.robomongo/
├── robo3t.vault          catalog, AES-256-GCM (only when a master password is set)
├── robo3t.json           catalog in plaintext (no master password)
├── robo3t.key            key for the built-in credential obfuscation (see §7)
├── conversations/        saved AI chats, one file per database.collection
│   └── <db>.<collection>.<name>.json
└── cache/                autocompletion cache (disposable, never encrypted)
```

The directory is created on first run. If it does not exist and a legacy
installation is found under `~/.3T/robo-3t/<version>/`, its catalog,
conversations, cache and key file are **copied** (never moved, never modified).
The legacy tree stays readable forever and can be deleted by the user when
convenient.

## 2. Threat model

| Scenario | Protected |
| --- | --- |
| Stolen or resold disk / laptop powered off | Yes: the vault is ciphertext + the KDF is deliberately slow |
| Backup or sync copy of `~/.robomongo` leaking | Yes, same as above |
| Another user on the same machine, without your login | Yes (file permissions plus encryption) |
| Malware or a hostile process running **as your user** while robomongo is unlocked | **No**: keys and plaintext live in RAM |
| Someone looking at your screen while the app is locked | Yes (visual lock, §6) |

Consequences worth repeating: **there is no password recovery.** If the master
password is lost, the vault cannot be decrypted. The backup file (Export) is the
only escape hatch, and it has its own passphrase.

## 3. Key derivation (scrypt)

```
key = scrypt(password = UTF-8 of the master password,
             salt     = 16 random bytes (stored in the envelope header),
             N        = 32768, r = 8, p = 1)      → 32 bytes
```

* `N·r·128 ≈ 34 MB` of memory, ~70–300 ms per attempt depending on the CPU.
  That is enough to make offline guessing uncomfortable while keeping unlocking
  interactive.
* Implemented with `EVP_PBE_scrypt` from OpenSSL (the same library the app
  already links for the MongoDB shell), so no extra dependency is shipped.
* The salt makes the same password produce different keys on different machines
  and prevents precomputed tables.
* The password is never stored, logged or written anywhere.

Subkeys are derived with **HKDF-SHA256** so different kinds of data never share a
key:

```
conversation_key = HKDF-SHA256(master_key, info = "robomongo/conversations/v1")
```

## 4. Cipher (AES-256-GCM)

Each encrypted file is a JSON envelope:

```json
{
  "envelope": "robomongo-crypto-envelope",
  "version": 1,
  "format": "robomongo-vault",          // or -conversation / -backup
  "kdf":    { "name": "scrypt", "n": 32768, "r": 8, "p": 1, "salt": "<base64>" },
  "cipher": { "name": "aes-256-gcm", "nonce": "<base64>", "tag": "<base64>" },
  "payload": "<base64 ciphertext>"
}
```

* The plaintext is **zlib compressed** before encryption (`qCompress`), which
  keeps the ~25 KB catalog small and hides its internal structure length.
* A **random 12-byte nonce** is generated for every write. Nonces are never
  reused with the same key.
* The **16-byte GCM authentication tag** provides integrity: a modified file, a
  wrong password or a truncated payload all fail to decrypt with the same clear
  error, so an attacker cannot tell which part was tampered with.
* The header is authenticated implicitly: it is not part of the ciphertext, but
  the salt/nonce/params are needed to derive the key, so changing them produces
  a decryption failure. (The `format` label is informational only.)

Files are written with `QFile` and truncated in place; no plaintext temporary
copy is created.

## 5. Lifecycle inside the application

```
startup
  ├─ migrate legacy data (copy only)                       [SettingsPaths]
  ├─ vault exists?
  │     └─ ask master password → derive key → decrypt catalog in RAM
  │        (wrong password / tampered file = same failure, retry)
  ├─ no vault?
  │     └─ read robo3t.json
  ├─ normal startup (EULA, style, main window)
  └─ first run / after import, and no vault:
        "Set a master password" screen (password + auto-lock, or "Not now")
```

* While the vault is unlocked, `VaultSession` holds the 32-byte key and the
  derived conversation subkey **in memory only**. `save()` re-encrypts with the
  same key (AES only, no scrypt) so the 28 save points in the UI stay instant.
* After enabling the master password, the plaintext `robo3t.json` is deleted; if
  the master password is removed, a fresh plaintext catalog is written and the
  vault removed.
* Changing the password re-derives the key from a **new salt** and rewrites the
  vault.

### Visual lock vs. cryptographic lock

`Lock now` (and the configurable auto-lock) only **covers the window**: it keeps
servers connected and queries open, exactly as the user left them. The key and
the decrypted catalog stay in memory on purpose.

That is a privacy screen, not a cryptographic lock: it protects against
shoulder-surfing, screen sharing and casual access to an unlocked session, but
**not** against code running as the same user, which can read process memory.
Real protection of data at rest is provided by the vault while the application
is closed.

## 6. Auto-lock

* Enabled only when a master password exists.
* Configurable: never / 5 / 15 / 30 / 60 minutes; default 15.
* The timer restarts on any keyboard or mouse activity in the application and is
  skipped while a modal dialog is open, so it never interrupts a backup or a
  connection edit in progress.
* `Options → Lock now` (`Ctrl+L`) locks on demand.

## 7. Credentials and the legacy `robo3t.key`

Robo 3T historically obfuscated passwords with a reversible XOR-based scheme
(`SimpleCrypt`) using a numeric key stored in `robo3t.key`. That is **not**
encryption: anyone with the two files can recover every password.

In robomongo 2.2.0:

* **With a master password**: the whole catalog (including those obfuscated
  fields) is inside the AES-GCM vault, so the obfuscated value is no longer
  reachable without the vault key. The legacy key file is kept because the field
  format is unchanged (it keeps old data readable and avoids a second migration).
* **Without a master password**: behaviour is unchanged from 2.1.0, i.e. the
  obfuscated passwords remain effectively unprotected. Setting a master password
  is strongly recommended.

## 8. Backups (Export / Restore)

The export is a **different secret** from the master password, on purpose: the
file leaves the machine and may be copied, mailed or stored in a cloud drive.

```
Export
  1. If a master password exists → ask it (proof of ownership; the catalog
     must be decrypted to include the credentials).
  2. Ask for the backup passphrase (minimum 8 characters) + confirmation.
  3. Optionally include the saved AI conversations.
  4. Build:  { app, version, createdAt, includesPasswords,
               connections[], conversations[] }
  5. Encrypt with scrypt(passphrase) + AES-256-GCM  → envelope
       format = "robomongo-backup"
  6. Write the file (default ~/robomongo-backup-YYYY-MM-DD.json).
```

* The backup passphrase is never stored, so a forgotten passphrase means an
  unrecoverable backup (the same rule as the master password, and the reason the
  export exists at all).
* Secrets inside the envelope are plaintext (user passwords, SSH passphrases,
  PEM passphrases) because they must be restorable on another machine, where the
  local `robo3t.key` does not exist. The envelope is what protects them.
* “Include passwords” can be turned off to share a backup that only carries
  hosts, users and settings.

```
Restore
  1. Open the file and ask its passphrase → decrypt.
  2. Match imported connections with existing ones:
        a. same uuid, else
        b. same connection name + host:port, else
        c. same host:port + same user name
  3. Show a table (one row per connection, one row per field) with
     "Current" vs "Imported", passwords hidden by default and a
     "Show passwords" toggle. The user unchecks whatever must be kept.
  4. Apply: checked conflicting connections are replaced, new ones are added,
     optionally the conversations are written back.
```

## 9. Limitations and non-goals

* No password recovery, no recovery key, no key escrow: by design.
* No HMAC over the header beyond what GCM already validates.
* The encryption protects **data at rest**; it cannot protect a running,
  unlocked process.
* `cache/` is not encrypted (autocompletion data, no secrets) and is disposable.
* If the file permissions of `~/.robomongo` are world readable, protection still
  relies on the ciphertext (but the directory should stay `0700`).
