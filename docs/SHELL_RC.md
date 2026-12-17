# Shell startup script (`rc.js`)

Robo executes a JavaScript file at the start of every shell scope, so the
functions you define there are available in **all query tabs** of a connection.
It is the Robo-specific equivalent of the mongo shell `.mongorc.js`.

## Where it lives

| Path | When |
| --- | --- |
| `~/.robomongo/rc.js` | default, plain text |
| `~/.robomongo/rc.js.enc` | used instead when a master password is configured (AES-256-GCM, subkey of the master key) |
| `~/.robomongo/rc.js.enc` → decrypted in memory | the shell never runs a tampered file: GCM authentication fails and the script is not executed, an error is written to the Logs panel |
| `~/.robomongorc.js`, `~/.mongorc.js` | **never executed**: only sources for an explicit import (see below); never modified |

Edit it from **Options → Preferences… → Shell script** (there is a text editor
there, with `Reload`, `Save`, `Remove` and `Import from legacy scripts...`).

When a master password is configured, **editing is only possible inside the
application**: the file on disk is ciphertext, and an external modification
breaks the GCM tag, so the shell refuses to run it.

## Importing scripts from older versions

Older Robo/Robomongo installs kept a startup script in the home directory
(`~/.robomongorc.js`, and the standard `~/.mongorc.js`). Those files are **never
executed anymore**: they are only read to offer an explicit import.

- **First run, inside the master-password screen**: when a master password is
  being created, the dialog lists every legacy file found with a checkbox
  (disabled until the password is valid; empty files are shown but cannot be
  selected). The selected files are concatenated into `rc.js` and stored
  encrypted with the new master key.
- **Only once**: the import is offered a single time. If you press *Not now*,
  robomongo explains that it will not ask again for security reasons.
- **Manually, later**: `Preferences → Shell script → Import from legacy
  scripts...` (requires a master password). It **does not write anything**: it
  puts the combined content into the editor so you can review it and press
  *Save*.
- **Concatenation rules**: `~/.mongorc.js` first, then `~/.robomongorc.js` (so
  the Robo-specific file can override generic helpers), each block preceded by a
  `// ===== Imported from <path> (<date>) =====` header. Shebangs (`#!...`) and
  BOMs are removed, files containing only comments are skipped, and content that
  is already present (for example a copy of the other file) is not duplicated.
- The original files are **never modified or deleted**.

## When it runs

`core/engine/ScriptEngine.cpp` executes it when a shell scope is created:

- once per connection, and again when the shell is re-initialized (reconnect,
  replica-set switch);
- in the single JS scope shared by all tabs of that connection;
- **after** `db = connect(...)`, and **before** `esprima`, `uuidhelpers` and
  `_verboseShell = true`, so those helpers are not available yet inside the
  script;
- errors are reported in the Logs panel (`Shell startup script error: ...`) and
  the statements after the failing one are skipped.

`rc.js` is the only shell startup script: the old preference to load
`.mongorc.js` no longer exists.

## What it can do

Anything JavaScript inside the shell scope: define helper functions and
variables, extend `DB`/`db` with sugar, change shell flags, or silence `print`.
It cannot touch files or processes (the scope only exposes shell objects).

## Editing and encryption

- With **no master password** the script is stored in plain text at
  `~/.robomongo/rc.js`.
- With a **master password** it is stored encrypted at `~/.robomongo/rc.js.enc`
  and the plain file is removed, so a third party cannot read or silently
  modify what the shell will run. Enabling the master password converts an
  existing plain script automatically; removing the password converts it back.
- If the master password is not available (app locked), the script is not
  loaded.

## Permissions

`~/.robomongo` is restricted to the owner (`0700`) and the script is stored with
`0600`, like the vault and the credential key. Windows relies on the user profile
ACLs instead.

## Backups

**Export connections** has an *Include the shell startup script (rc.js)*
checkbox. The script travels **inside the encrypted backup envelope**, like the
connections and the AI conversations. On **Restore**, a matching checkbox lets
you replace the current script (it is enabled only when the backup contains
one, and it is checked by default only when you do not have a script yet).

## Examples

### `toCSV()` — export a cursor to CSV

```javascript
// Export to CSV function
function toCSV (deliminator, textQualifier) 
{
    var count = -1;
    var headers = [];
    var data = {};

    var cursor = this;

    deliminator = deliminator == null ? ',' : deliminator;
    textQualifier = textQualifier == null ? '\"' : textQualifier;

    while (cursor.hasNext()) {

        var array = new Array(cursor.next());

        count++;

        for (var index in array[0]) {
            if (headers.indexOf(index) == -1) {
                headers.push(index);
            }
        }

        for (var i = 0; i < array.length; i++) {
            for (var index in array[i]) {
                data[count + '_' + index] = array[i][index];
            }
        }
    }

    var line = '';

    for (var index in headers) {
        line += textQualifier + headers[index] + textQualifier + deliminator;
    }

    line = line.slice(0, -1);
    print(line);

    for (var i = 0; i < count + 1; i++) {

        var line = '';
        var cell = '';
        for (var j = 0; j < headers.length; j++) {
            cell = data[i + '_' + headers[j]];
            if (cell == undefined) cell = '';
	    if ( cell.toString() === "[object BSON]"){
		for (const key of Object.keys(cell)) {
			line += textQualifier + cell[key] + textQualifier + deliminator;
		}	
	    } else if ( cell instanceof Date) {
		    line += textQualifier + cell.toISOString() + textQualifier + deliminator;
	    } else {
		    line += textQualifier + cell + textQualifier + deliminator;
	    }
        }

        line = line.slice(0, -1);
        print(line);
    }
}
DBQuery.prototype.toCSV=toCSV; //regular find
DBCommandCursor.prototype.toCSV=toCSV; //aggregates
```

Usage:

```javascript
db.users.find({ active: true }).toCSV();          // comma separated
db.users.find().toCSV(';');                        // semicolon
db.orders.find().toCSV(',', "'");                  // single-quoted cells
```

Notes:

- It prints to the shell output, so `Copy` or `Export results` the text block.
- Nested documents are flattened one level (`cell[key]`), arrays are printed as
  their `toString()`.
- It works on any cursor (`find`, `aggregate`, `find().sort()`...).

### Other useful helpers

```javascript
// Count documents in a collection, quickly
DB.count = function (name, query) {
    return db.getCollection(name).count(query || {});
};

// Show the size of a collection in MB
DB.sizeMb = function (name) {
    var s = db.getCollection(name).stats();
    return (s.size / 1024 / 1024).toFixed(2) + ' MB';
};

// Explain the last query
DB.explain = function (name, query) {
    return db.getCollection(name).find(query || {}).explain('executionStats');
};
```

## Troubleshooting

| Symptom | Cause |
| --- | --- |
| Nothing defined by the script is available | The script failed: check the Logs panel (`Shell startup script error: ...`) |
| `The shell startup script could not be decrypted` | The file was modified outside the app; restore it from a backup or edit it again in Preferences |
| Helpers missing in old tabs | The script is read when a scope starts: reopen the tab (or reconnect) after saving |
