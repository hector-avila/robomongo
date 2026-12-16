# AI Assistant (OpenRouter)

The AI assistant is a right-side dock that analyzes the selected collection and
helps write queries and aggregations. It is disabled by default.

## Enabling it

1. Open the dock: click the robot-face button on the right edge (below the
   toolbar), or use `View -> AI Assistant` (`Ctrl+Alt+A`).
2. Press **Settings...** in the dock (or `Preferences`, if visible in your build).
3. Check **Enable AI assistant**, paste an OpenRouter API key, and press
   **Load models** to pick a model (`openrouter/auto` works as a default).
4. Select a collection in the explorer and press **Analyze collection**.

The API key is stored in `robo3t.json`, encrypted with the same mechanism used
for stored connection passwords.

## What is sent

Only the inferred schema: field paths, observed BSON types, presence
percentages, existing indexes and, if you opt in, a few truncated sample values.
Whole documents never leave the machine. **Preview** shows the exact payload.

Schema inference is limited by `Documents to sample` (default 25) and
`Max fields in prompt` (default 80) in the preferences.

## Driver selection

Sampling mirrors the normal query path:

| Connection | Driver used |
| --- | --- |
| Modern server (>= 5.1), including TLS and replica sets | `mongocxx` |
| Legacy server (3.6 - 4.4) | embedded MongoDB 4.2 client |
| SSH tunnel | embedded client first, `mongocxx` as fallback (the tunnel is not modelled by the driver URI) |

The same selection applies to reads (paging, result export), which is why the
modern driver URI carries the TLS and `replicaSet` options.

The embedded MongoDB 4.2 client speaks the legacy wire protocol, which modern
servers reject with errors such as:

```
BSON field 'FindCommandRequest.ntoreturn' is an unknown field
```

If both drivers fail (for example a replica set on a modern server, where
`mongocxx` is not used for queries), the assistant reports the situation instead
of the raw server error.

## Actions

| Action | Behaviour |
| --- | --- |
| `Analyze collection` | Samples documents and asks for a description, filter candidates, index advice and example queries |
| input box + `Send` | Asks for a query/aggregation in natural language, with schema context |
| `Apply to editor` | Copies the first code block of the last answer into the active query tab (does not run it) |
| `Explain query` | Explains the query in the active tab: schema usage, index usage, problems |
| `Explain error` | Diagnoses the last recorded error of the active tab |
| `Preview` | Shows the exact prompt payload |
| `Save...` | Stores the conversation for the current database.collection |
| `Load...` | Opens a saved conversation for the current database.collection |
| `Copy` / `Clear` | Clipboard / reset the conversation |

## Reasoning

When the selected model exposes its reasoning (for example `deepseek/*` or
`openai/o*`), each answer gets a collapsed `Reasoning (N chars)` row with an
arrow toggle. It is off-switchable in the preferences (`Show the model reasoning`)
because reasoning tokens are billed.

## Saved conversations

Conversations are stored as JSON under
`~/.3T/robo-3t/<version>/conversations/`, with one file per
`database.collection.name`:

```
shop.orders.orders_by_status.json
```

They are intentionally keyed by database + collection and **not** by server, so
a conversation captured against `dev` can be loaded on the same collection of
`qa` or `prod` and continue from there. The dialog lists the server each
conversation was captured from, and shows a notice when it differs from the
current one. Loading a conversation restores the transcript (including
reasoning) and the follow-up questions keep that context.

Answers stream by default; turn it off with **Stream answers as they are
generated** in the preferences.

The main window always starts maximized.
