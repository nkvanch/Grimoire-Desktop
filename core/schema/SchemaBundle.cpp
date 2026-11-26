#include "core/schema/SchemaBundle.h"

#include "core/schema/ChoiceOutputs.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace grimoire {

namespace {

constexpr size_t kMaxFieldsPerSchema = 200;
constexpr size_t kMaxUserSchemas = 100;

} // namespace

std::string SchemaBundle::idProblem(const std::string& id, const SchemaBundleBuiltins& builtins) {
    if (id.empty()) return "a category needs an id";
    if (id.size() > 64) return "the id is longer than 64 characters";
    if (!std::isalnum(static_cast<unsigned char>(id.front())) || std::isupper(static_cast<unsigned char>(id.front()))) {
        return "the id must start with a lowercase letter or digit";
    }
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return "the id may use only lowercase letters, digits, '_', '-' and '.'";
    }
    // the ids the application itself uses, and the content types it has tables for (a generic record's type is its schema id)
    std::vector<std::string> namespaces = {"grimoire.", "std."};
    namespaces.insert(namespaces.end(), builtins.reservedNamespaces.begin(), builtins.reservedNamespaces.end());
    for (const auto& reserved : namespaces) {
        if (id.rfind(reserved, 0) == 0) return "the id is in the reserved namespace '" + reserved + "'";
    }
    std::vector<std::string> ids = {"schema"};
    ids.insert(ids.end(), builtins.reservedIds.begin(), builtins.reservedIds.end());
    for (const auto& builtIn : ids) {
        if (id == builtIn) return "'" + id + "' is a built-in content type";
    }
    return std::string();
}

bool SchemaBundle::isUserSchema(const std::string& id) const { return std::find(userIds_.begin(), userIds_.end(), id) != userIds_.end(); }

const RejectedSchema* SchemaBundle::rejectionOf(const std::string& id) const {
    for (const auto& r : rejected_)
        if (r.id == id) return &r;
    return nullptr;
}

std::shared_ptr<const SchemaBundle> SchemaBundle::build(const std::vector<OrderedJson>& userSchemas, const SchemaBundleBuiltins& builtins) {
    struct Candidate {
        SchemaDefinition definition;
    };
    std::vector<RejectedSchema> rejected;
    std::vector<Candidate> candidates;

    // 1. each document on its own: parseable, a usable id, a sane size; a later document with the same id replaces an earlier one
    std::map<std::string, size_t> position;
    for (const auto& json : userSchemas) {
        const std::string guess = json.is_object() && json.contains("id") && json["id"].is_string() ? json["id"].get<std::string>() : std::string("(no id)");
        auto parsed = SchemaDefinition::fromJson(json);
        if (!parsed) {
            rejected.push_back({guess, parsed.error().message + (parsed.error().path.empty() ? std::string() : " (" + parsed.error().path + ")")});
            continue;
        }
        if (const std::string problem = idProblem(parsed->id, builtins); !problem.empty()) {
            rejected.push_back({parsed->id, problem});
            continue;
        }
        if (parsed->fields.size() > kMaxFieldsPerSchema) {
            rejected.push_back({parsed->id, "it has more than " + std::to_string(kMaxFieldsPerSchema) + " fields"});
            continue;
        }
        auto seen = position.find(parsed->id);
        if (seen != position.end()) {
            candidates[seen->second].definition = std::move(*parsed);
            continue;
        }
        position[parsed->id] = candidates.size();
        candidates.push_back({std::move(*parsed)});
    }
    while (candidates.size() > kMaxUserSchemas) {
        rejected.push_back({candidates.back().definition.id, "there are more than " + std::to_string(kMaxUserSchemas) + " categories"});
        candidates.pop_back();
    }

    // 2. build against the built-ins; set aside what the registries refuse, and what points at something that is gone, until it holds
    for (;;) {
        auto bundle = std::make_shared<SchemaBundle>(Private{});
        bundle->rejected_ = rejected;
        auto shipped = [&]() -> Result<void> {
            addBuiltinFieldKinds(bundle->kinds_);
            bundle->kinds_.freeze();
            if (auto r = addBuiltinMechanicSchemas(bundle->schemas_); !r) return r;
            if (builtins.addSchemas) {
                if (auto r = builtins.addSchemas(bundle->schemas_); !r) return r;
            }
            return {};
        }();
        if (!shipped) {
            bundle->problem_ = "the built-in schemas are unsound: " + shipped.error().message;
            return bundle;
        }

        std::vector<Candidate> kept;
        bool changed = false;
        for (auto& c : candidates) {
            auto added = bundle->schemas_.add(c.definition);
            if (!added) {
                rejected.push_back({c.definition.id, added.error().message + (added.error().path.empty() ? std::string() : " (" + added.error().path + ")")});
                changed = true;
                continue;
            }
            kept.push_back(c);
        }
        std::set<std::string> broken;
        for (const auto& id : bundle->schemas_.schemasWithUnresolvedReferences()) broken.insert(id);
        if (!broken.empty()) {
            std::vector<Candidate> still;
            for (auto& c : kept) {
                if (broken.count(c.definition.id)) {
                    rejected.push_back({c.definition.id, "it points at a schema that does not exist"});
                    changed = true;
                } else {
                    still.push_back(std::move(c));
                }
            }
            kept = std::move(still);
        }
        if (changed) {
            candidates = std::move(kept);
            continue;   // rebuild without them: a registry cannot take a schema back out
        }

        if (auto frozen = bundle->schemas_.freeze(); !frozen) {
            bundle->problem_ = "the schemas could not be frozen: " + frozen.error().message;
            return bundle;
        }
        auto mechanics = [&]() -> Result<void> {
            if (auto r = addBuiltinMechanics(bundle->mechanics_); !r) return r;
            if (builtins.addMechanics) {
                if (auto r = builtins.addMechanics(bundle->mechanics_); !r) return r;
            }
            return bundle->mechanics_.freeze();
        }();
        if (!mechanics) {
            bundle->problem_ = "the mechanics could not be frozen: " + mechanics.error().message;
            return bundle;
        }
        bundle->rejected_ = rejected;
        for (const auto& c : candidates) bundle->userIds_.push_back(c.definition.id);
        return bundle;
    }
}

ValidationReport SchemaBundle::check(const std::string& schemaId, const OrderedJson& record,
                                     std::function<bool(const std::string&, const std::string&)> definitionExists) const {
    Definition definition;
    definition.id = record.is_object() ? textMember(record, "id") : std::string();
    definition.schemaId = schemaId;
    definition.name = record.is_object() ? textMember(record, "name") : std::string();
    definition.properties = record;
    if (!schemas_.find(schemaId)) {
        return {makeIssue(Severity::Error, ValidationCategory::Reference, ErrorCode::MissingReference, "no category named '" + schemaId + "' is defined")};
    }
    ValidationReport report = schemas_.validateDefinition(definition, std::move(definitionExists), choiceLookupFor(record));
    for (auto& issue : checkMechanics(definition, schemas_, mechanics_).issues) report.push_back(std::move(issue));
    return report;
}

} // namespace grimoire
