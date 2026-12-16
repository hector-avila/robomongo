#include "robomongo/core/ai/AiSchema.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace Robomongo
{
    namespace ai
    {
        namespace
        {
            constexpr std::size_t MaxSampleValueLength = 40;
            constexpr int MaxSamplesPerField = 3;

            std::string truncate(const std::string &value, std::size_t limit = MaxSampleValueLength)
            {
                if (value.size() <= limit)
                    return value;
                return value.substr(0, limit) + "...";
            }

            std::string toLowerAscii(std::string value)
            {
                std::transform(value.begin(), value.end(), value.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                return value;
            }

            /**
             * @brief Short, stable type name for a BSON element.
             * Arrays are reported as "array<elementType>".
             */
            std::string typeNameOf(const mongo::BSONElement &element)
            {
                if (element.type() == mongo::Array) {
                    std::string inner = "unknown";
                    try {
                        mongo::BSONObj const arrayObj = element.Obj();
                        auto it = arrayObj.begin();
                        if (it != arrayObj.end())
                            inner = typeNameOf(*it);
                        else
                            inner = "empty";
                    } catch (...) {
                        inner = "unknown";
                    }
                    return "array<" + inner + ">";
                }

                return toLowerAscii(std::string(mongo::typeName(element.type())));
            }

            /**
             * @brief A short printable representation of a scalar value.
             * Subdocuments and arrays are never printed.
             */
            bool sampleValueOf(const mongo::BSONElement &element, std::string &out)
            {
                switch (element.type()) {
                    case mongo::String:
                    case mongo::Symbol:
                    case mongo::NumberDouble:
                    case mongo::NumberInt:
                    case mongo::NumberLong:
                    case mongo::NumberDecimal:
                    case mongo::Bool:
                    case mongo::jstOID:
                    case mongo::Date:
                    case mongo::bsonTimestamp:
                        out = truncate(element.toString(false, false));
                        return true;
                    default:
                        return false;
                }
            }

            class SchemaCollector
            {
            public:
                explicit SchemaCollector(std::map<std::string, FieldInfo> &fields)
                    : _fields(fields) {}

                void collect(const mongo::BSONObj &object, const std::string &prefix)
                {
                    for (auto const &element : object) {
                        std::string const fieldName { element.fieldNameStringData() };
                        if (fieldName.empty() || fieldName == "?")
                            continue;

                        std::string const path { prefix.empty() ? fieldName : prefix + "." + fieldName };

                        FieldInfo &field = _fields[path];
                        field.path = path;
                        field.present += 1;
                        field.types[typeNameOf(element)] += 1;

                        std::string sample;
                        if (sampleValueOf(element, sample) &&
                            std::find(field.samples.begin(), field.samples.end(), sample) == field.samples.end() &&
                            static_cast<int>(field.samples.size()) < MaxSamplesPerField) {
                            field.samples.push_back(sample);
                        }

                        if (element.type() == mongo::Object && _depth < MaxDepth)
                            withDepth([&] { collect(element.Obj(), path); });
                        else if (element.type() == mongo::Array && _depth < MaxDepth)
                            collectArray(element, path + "[]");
                    }
                }

            private:
                template <typename Fn>
                void withDepth(Fn fn)
                {
                    ++_depth;
                    fn();
                    --_depth;
                }

                void collectArray(const mongo::BSONElement &element, const std::string &path)
                {
                    mongo::BSONObj const arrayObj = element.Obj();
                    for (auto const &item : arrayObj) {
                        if (item.type() != mongo::Object)
                            continue;

                        withDepth([&] {
                            for (auto const &sub : item.Obj()) {
                                std::string const subPath {
                                    path + "." + sub.fieldNameStringData().toString()
                                };

                                FieldInfo &field = _fields[subPath];
                                field.path = subPath;
                                field.present += 1;
                                field.types[typeNameOf(sub)] += 1;

                                std::string sample;
                                if (sampleValueOf(sub, sample) &&
                                    std::find(field.samples.begin(), field.samples.end(), sample) ==
                                        field.samples.end() &&
                                    static_cast<int>(field.samples.size()) < MaxSamplesPerField) {
                                    field.samples.push_back(sample);
                                }

                                if (sub.type() == mongo::Object && _depth < MaxDepth)
                                    collect(sub.Obj(), subPath);
                            }
                        });
                    }
                }

                static constexpr int MaxDepth = 6;

                std::map<std::string, FieldInfo> &_fields;
                int _depth = 0;
            };

            std::string percentage(int part, int total)
            {
                if (total <= 0)
                    return "0%";

                char buffer[16];
                std::snprintf(buffer, sizeof(buffer), "%d%%", (part * 100) / total);
                return buffer;
            }
        }

        std::string FieldInfo::typesToText(int totalDocuments) const
        {
            std::string result;
            for (auto const &type : types) {
                if (!result.empty())
                    result += ", ";
                result += type.first + " (" + percentage(type.second, totalDocuments) + ")";
            }
            return result;
        }

        CollectionSchema buildCollectionSchema(const std::string &server,
                                               const std::string &database,
                                               const std::string &collection,
                                               const std::vector<mongo::BSONObj> &documents,
                                               const std::vector<std::string> &indexes)
        {
            CollectionSchema schema;
            schema.server = server;
            schema.database = database;
            schema.collection = collection;
            schema.indexes = indexes;
            schema.documentsSampled = static_cast<int>(documents.size());

            std::map<std::string, FieldInfo> fields;
            SchemaCollector collector { fields };
            for (auto const &document : documents)
                collector.collect(document, std::string());

            schema.fields.reserve(fields.size());
            for (auto const &entry : fields)
                schema.fields.push_back(entry.second);

            return schema;
        }

        std::string CollectionSchema::toPromptText(int maxFields, bool includeSamples) const
        {
            std::string text;

            text += "Collection: " + database + "." + collection + "\n";
            text += "Documents sampled: " + std::to_string(documentsSampled);
            if (sampleTruncated)
                text += " (sample limited)";
            text += "\n";

            if (!indexes.empty()) {
                text += "Indexes:\n";
                for (auto const &index : indexes)
                    text += "  - " + index + "\n";
            } else {
                text += "Indexes: none reported\n";
            }

            if (isEmpty()) {
                text += "Fields: the collection is empty, no schema could be inferred.\n";
                return text;
            }

            text += "Fields (path : types : presence):\n";

            int printed = 0;
            int const limit = maxFields > 0 ? maxFields : static_cast<int>(fields.size());
            for (auto const &field : fields) {
                if (printed >= limit) {
                    text += "  ... " + std::to_string(fields.size() - printed) + " more fields elided\n";
                    break;
                }

                text += "  " + field.path + " : " + field.typesToText(documentsSampled) +
                        " : " + percentage(field.present, documentsSampled) + "\n";
                ++printed;
            }

            if (includeSamples) {
                std::string samples;
                for (auto const &field : fields) {
                    if (field.samples.empty())
                        continue;

                    samples += "  " + field.path + ": ";
                    for (std::size_t i = 0; i < field.samples.size(); ++i) {
                        if (i)
                            samples += ", ";
                        samples += field.samples[i];
                    }
                    samples += "\n";
                }

                if (!samples.empty())
                    text += "Sample values (truncated):\n" + samples;
            }

            return text;
        }
    }
}
