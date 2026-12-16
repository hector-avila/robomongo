#pragma once

#include <string>

namespace Robomongo
{
    namespace ai
    {
        struct CollectionSchema;

        /**
         * @brief Which MongoDB generation and query flavour the answer must target.
         */
        struct QueryDialect
        {
            /**
             * True when queries will run through the embedded MongoDB 4.2 shell
             * (the only execution path the AI assistant uses today).
             */
            bool legacyShell = true;

            /**
             * Server version reported by the connection, e.g. "3.6.23" or "7.0.5".
             */
            std::string serverVersion;

            /**
             * Human readable driver label, e.g. "Legacy driver 4.2".
             */
            std::string driverLabel = "Legacy driver 4.2";
        };

        /**
         * @brief System prompt describing the assistant role and hard constraints.
         */
        std::string systemPrompt(const QueryDialect &dialect);

        /**
         * @brief Prompt that asks for an analysis of the collection shape and
         *        for query/aggregation ideas.
         */
        std::string analysisPrompt(const CollectionSchema &schema,
                                   const QueryDialect &dialect,
                                   int maxFields,
                                   bool includeSamples);

        /**
         * @brief Prompt that asks for a query or aggregation for a natural
         *        language request.
         */
        std::string generationPrompt(const CollectionSchema &schema,
                                     const QueryDialect &dialect,
                                     const std::string &request,
                                     int maxFields,
                                     bool includeSamples);

        /**
         * @brief Prompt that asks for an explanation of an existing query.
         */
        std::string explainQueryPrompt(const CollectionSchema &schema,
                                       bool hasSchema,
                                       const QueryDialect &dialect,
                                       const std::string &code,
                                       int maxFields,
                                       bool includeSamples);

        /**
         * @brief Prompt that asks to diagnose an execution error.
         */
        std::string explainErrorPrompt(const QueryDialect &dialect,
                                       const std::string &code,
                                       const std::string &errorMessage);

        /**
         * @brief Prompt used when no collection context is available.
         */
        std::string generalPrompt(const QueryDialect &dialect, const std::string &request);
    }
}
