#pragma once

#include <map>
#include <string>
#include <vector>

#include <mongo/bson/bsonobj.h>

namespace Robomongo
{
    namespace ai
    {
        /**
         * @brief Inferred information about one (possibly nested) document field.
         */
        struct FieldInfo
        {
            std::string path;

            /**
             * BSON type name (e.g. "string", "objectId") mapped to the number of
             * sampled documents in which this field had that type.
             */
            std::map<std::string, int> types;

            /**
             * Number of sampled documents that contain this field.
             */
            int present = 0;

            /**
             * Short, distinct, truncated values. Only filled when sample values
             * are explicitly requested. Never contains whole subdocuments.
             */
            std::vector<std::string> samples;

            /**
             * Human-readable type list, e.g. "string (90%), int32 (10%)".
             */
            std::string typesToText(int totalDocuments) const;
        };

        /**
         * @brief Schema inferred from a document sample of a single collection.
         */
        struct CollectionSchema
        {
            std::string server;
            std::string database;
            std::string collection;

            int documentsSampled = 0;
            bool sampleTruncated = false;

            std::vector<std::string> indexes;
            std::vector<FieldInfo> fields;

            bool isEmpty() const { return documentsSampled == 0; }

            /**
             * @brief Compact text representation used as part of the AI prompt.
             *
             * @param maxFields       maximum number of fields to describe.
             * @param includeSamples  include truncated sample values.
             */
            std::string toPromptText(int maxFields, bool includeSamples) const;
        };

        /**
         * @brief Infers a CollectionSchema from a set of sampled documents.
         *
         * Only field names, observed types and (optionally) truncated sample
         * values are kept. Whole documents are never stored, so callers can
         * decide to keep the payload local.
         */
        CollectionSchema buildCollectionSchema(const std::string &server,
                                               const std::string &database,
                                               const std::string &collection,
                                               const std::vector<mongo::BSONObj> &documents,
                                               const std::vector<std::string> &indexes);
    }
}
