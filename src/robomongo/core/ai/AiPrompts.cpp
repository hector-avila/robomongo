#include "robomongo/core/ai/AiPrompts.h"

#include "robomongo/core/ai/AiSchema.h"

namespace Robomongo
{
    namespace ai
    {
        namespace
        {
            std::string serverLine(const QueryDialect &dialect)
            {
                std::string line = "Execution path: " + dialect.driverLabel;
                if (dialect.legacyShell)
                    line += " (embedded MongoDB 4.2 shell/client)";
                if (!dialect.serverVersion.empty())
                    line += "\nTarget server version: MongoDB " + dialect.serverVersion;
                return line;
            }

            std::string versionRule(const QueryDialect &dialect)
            {
                std::string rule =
                    "- The query runs inside the embedded MongoDB 4.2 shell. Use syntax that "
                    "this shell parses: JavaScript, db.collection.find(...) and "
                    "db.collection.aggregate([...]).\n"
                    "- Never use commands removed in modern servers (getLastError, "
                    "db.collection.count() as a compatibility shortcut for correctness-critical "
                    "code, or the legacy $eval).\n";

                if (!dialect.serverVersion.empty())
                    rule += "- Do not use aggregation stages or operators that do not exist in "
                            "server version " + dialect.serverVersion + ".\n";

                return rule;
            }
        }

        std::string systemPrompt(const QueryDialect &dialect)
        {
            std::string prompt;

            prompt +=
                "You are the MongoDB assistant built into Robo 3T (dino-robomongo), a native "
                "MongoDB GUI. You help users understand their collections and write correct "
                "MongoDB queries and aggregation pipelines.\n\n";

            prompt += serverLine(dialect) + "\n\n";

            prompt += "Rules:\n";
            prompt += versionRule(dialect);
            prompt +=
                "- Base your answer only on the schema provided. Do not invent field names.\n"
                "- Prefer read-only queries. Only propose writes, $out or $merge if the user "
                "explicitly asks for them, and say so clearly.\n"
                "- When you output code, put it in a single fenced ```javascript block, ready to "
                "paste and run.\n"
                "- Be concise. Explain the important choices (index usage, filters, stages) "
                "in a few short bullets after the code.\n";

            return prompt;
        }

        std::string analysisPrompt(const CollectionSchema &schema,
                                   const QueryDialect &dialect,
                                   int maxFields,
                                   bool includeSamples)
        {
            std::string prompt = "Analyze this collection and help me query it.\n\n";
            prompt += serverLine(dialect) + "\n\n";
            prompt += "Schema (inferred locally from a document sample):\n";
            prompt += schema.toPromptText(maxFields, includeSamples);
            prompt += "\n";

            prompt +=
                "Answer with:\n"
                "1. A short description of what this collection appears to hold.\n"
                "2. Which fields are good filter candidates, and which existing indexes could "
                "serve them.\n"
                "3. Three useful example queries or aggregations for this data, each in its own "
                "```javascript block, with a one-line explanation before it.\n"
                "4. Any data-quality warnings (inconsistent types, missing fields, arrays of "
                "mixed documents).\n";

            return prompt;
        }

        std::string generationPrompt(const CollectionSchema &schema,
                                     const QueryDialect &dialect,
                                     const std::string &request,
                                     int maxFields,
                                     bool includeSamples)
        {
            std::string prompt = "Write a MongoDB query or aggregation for this request.\n\n";
            prompt += "Request: " + request + "\n\n";
            prompt += serverLine(dialect) + "\n\n";
            prompt += "Schema (inferred locally from a document sample):\n";
            prompt += schema.toPromptText(maxFields, includeSamples);
            prompt += "\n";

            prompt +=
                "Answer with:\n"
                "1. One ```javascript block with the ready-to-run query or pipeline.\n"
                "2. A short bullet list explaining the filter/stages and how they match the "
                "schema.\n"
                "3. If the request is ambiguous, state the assumption you made in one line.\n";

            return prompt;
        }

        std::string explainQueryPrompt(const CollectionSchema &schema,
                                       bool hasSchema,
                                       const QueryDialect &dialect,
                                       const std::string &code,
                                       int maxFields,
                                       bool includeSamples)
        {
            std::string prompt = "Explain this MongoDB query/aggregation.\n\n";
            prompt += "Code:\n```javascript\n" + code + "\n```\n\n";
            prompt += serverLine(dialect) + "\n\n";

            if (hasSchema) {
                prompt += "Schema (inferred locally from a document sample):\n";
                prompt += schema.toPromptText(maxFields, includeSamples);
                prompt += "\n";
            } else {
                prompt += "No schema is available for this collection.\n\n";
            }

            prompt +=
                "Answer with:\n"
                "1. What the query returns, in one or two sentences.\n"
                "2. Which parts of the schema it uses, and whether any referenced field was not "
                "seen in the sample.\n"
                "3. Index usage: which existing index (if any) can serve it, and what index would "
                "help.\n"
                "4. Correctness or performance issues, each as a short bullet.\n"
                "5. Only if something is clearly wrong, a ```javascript block with the fixed "
                "version.\n";

            return prompt;
        }

        std::string explainErrorPrompt(const QueryDialect &dialect,
                                       const std::string &code,
                                       const std::string &errorMessage)
        {
            std::string prompt = "A MongoDB query failed in this client. Explain why and how to fix it.\n\n";
            prompt += "Error:\n```\n" + errorMessage + "\n```\n\n";

            if (!code.empty())
                prompt += "Query that was executed:\n```javascript\n" + code + "\n```\n\n";

            prompt += serverLine(dialect) + "\n\n";

            prompt +=
                "Answer with:\n"
                "1. The likely cause, in plain language.\n"
                "2. What to check on the server (indexes, permissions, field types) if the error "
                "is not caused by the query itself.\n"
                "3. A corrected ```javascript block, or a command to inspect the problem, if "
                "that applies.\n";
            return prompt;
        }

        std::string generalPrompt(const QueryDialect &dialect, const std::string &request)
        {
            std::string prompt;
            prompt += serverLine(dialect) + "\n\n";
            prompt += "Question: " + request + "\n\n";
            prompt +=
                "Answer concisely. If the question needs collection-specific details, say what "
                "context is missing and select a collection in the explorer so that a schema can "
                "be inferred.\n";
            return prompt;
        }
    }
}
