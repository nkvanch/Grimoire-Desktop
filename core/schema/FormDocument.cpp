#include "core/schema/FormDocument.h"
#include "core/io/JsonParse.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <set>

namespace grimoire {

namespace {

constexpr int kMaxBlankDepth = 8;

FormField toForm(const SchemaField& f) {
    FormField out;
    out.id = f.id;
    out.label = f.label.empty() ? f.id : f.label;
    out.kind = f.kind;
    out.optional = flagMember(f.constraints, "optional", false);
    out.level = textMember(f.constraints, "level", "basic");
    out.constraints = f.constraints;
    return out;
}

FormField synthesized(const std::string& kind, const OrderedJson& constraints) {
    FormField out;
    out.kind = kind;
    out.constraints = constraints.is_object() ? constraints : OrderedJson::object();
    return out;
}

} // namespace

FormDocument::FormDocument(std::shared_ptr<const SchemaBundle> bundle, std::string schemaId, OrderedJson record)
    : bundle_(std::move(bundle)), schemaId_(std::move(schemaId)), record_(std::move(record)) {}

bool FormDocument::schemaKnown() const { return bundle_->schemas().find(schemaId_) != nullptr; }

std::string FormDocument::labelOf(const std::string& schemaId) const {
    const SchemaDefinition* schema = bundle_->schemas().find(schemaId);
    return schema && !schema->label.empty() ? schema->label : schemaId;
}

int viewRank(const std::string& view) { return view == "expert" ? 2 : view == "advanced" ? 1 : 0; }

bool shownIn(const FormField& field, const std::string& view) { return viewRank(field.level) <= viewRank(view); }

std::vector<std::string> FormDocument::hiddenInUse(const std::string& view) const {
    std::vector<std::string> out;
    if (!record_.is_object()) return out;
    for (const auto& field : fieldsOf(schemaId_)) {
        if (shownIn(field, view) || !record_.contains(field.id)) continue;
        if (record_[field.id] != blank(field, 0)) out.push_back(field.id);
    }
    return out;
}

std::vector<FormField> FormDocument::fieldsOf(const std::string& schemaId) const {
    std::vector<FormField> out;
    if (const SchemaDefinition* schema = bundle_->schemas().find(schemaId)) {
        for (const auto& f : schema->fields) out.push_back(toForm(f));
    }
    return out;
}

std::vector<std::string> FormDocument::choiceIds() const {
    std::vector<std::string> out;
    if (record_.is_object() && record_.contains("choices") && record_["choices"].is_array()) {
        for (const auto& c : record_["choices"]) {
            if (c.is_object() && c.contains("id") && c["id"].is_string()) out.push_back(c["id"].get<std::string>());
        }
    }
    return out;
}

// ---- paths ---------------------------------------------------------------------------------------------------------------

Result<std::vector<FormDocument::Step>> FormDocument::parse(const std::string& path) {
    std::vector<Step> steps;
    size_t i = 0;
    while (i < path.size()) {
        if (path[i] == '.') {
            if (i == 0 || i + 1 >= path.size()) return fail(ErrorCode::InvalidSchema, "malformed path '" + path + "'", path);
            ++i;
            continue;
        }
        if (path[i] == '[') {
            const size_t close = path.find(']', i);
            if (close == std::string::npos || close == i + 1) return fail(ErrorCode::InvalidSchema, "malformed path '" + path + "'", path);
            Step s;
            s.isIndex = true;
            const std::string digits = path.substr(i + 1, close - i - 1);
            if (digits.find_first_not_of("0123456789") != std::string::npos || digits.size() > 9) {
                return fail(ErrorCode::InvalidSchema, "malformed path '" + path + "'", path);
            }
            s.index = static_cast<size_t>(std::stoul(digits));
            steps.push_back(s);
            i = close + 1;
            continue;
        }
        const size_t end = path.find_first_of(".[", i);
        Step s;
        s.key = path.substr(i, end == std::string::npos ? std::string::npos : end - i);
        steps.push_back(s);
        i = end == std::string::npos ? path.size() : end;
    }
    return steps;
}

std::optional<FormField> FormDocument::resolve(const std::vector<Step>& steps) const {
    const SchemaDefinition* root = bundle_->schemas().find(schemaId_);
    if (!root || steps.empty()) return std::nullopt;
    std::optional<FormField> current;
    for (const auto& s : steps) {
        if (!current) {
            if (s.isIndex) return std::nullopt;
            const SchemaField* f = root->field(s.key);
            if (!f) return std::nullopt;
            current = toForm(*f);
            continue;
        }
        const FormField c = *current;
        if (c.kind == "object") {
            if (s.isIndex || !c.constraints.contains("schema") || !c.constraints["schema"].is_string()) return std::nullopt;
            const SchemaDefinition* sub = bundle_->schemas().find(c.constraints["schema"].get<std::string>());
            const SchemaField* f = sub ? sub->field(s.key) : nullptr;
            if (!f) return std::nullopt;
            current = toForm(*f);
        } else if (c.kind == "list") {
            if (!s.isIndex) return std::nullopt;
            if (c.constraints.contains("itemSchema") && c.constraints["itemSchema"].is_string()) {
                OrderedJson k = OrderedJson::object();
                k["schema"] = c.constraints["itemSchema"];
                current = synthesized("object", k);
            } else if (c.constraints.contains("itemKind") && c.constraints["itemKind"].is_string()) {
                current = synthesized(c.constraints["itemKind"].get<std::string>(), c.constraints.value("itemConstraints", OrderedJson::object()));
            } else {
                return std::nullopt;
            }
        } else if (c.kind == "reference_list") {
            if (!s.isIndex) return std::nullopt;
            current = synthesized("reference", c.constraints.contains("schema") ? OrderedJson{{"schema", c.constraints["schema"]}} : OrderedJson::object());
        } else if (c.kind == "fixed_or_choice") {
            if (s.isIndex) return std::nullopt;
            if (s.key == "fixed") {
                if (!c.constraints.contains("valueKind") || !c.constraints["valueKind"].is_string()) return std::nullopt;
                current = synthesized(c.constraints["valueKind"].get<std::string>(), c.constraints.value("valueConstraints", OrderedJson::object()));
            } else if (s.key == "choiceId") {
                current = synthesized("text", OrderedJson::object());
            } else {
                return std::nullopt;
            }
        } else {
            return std::nullopt;
        }
    }
    return current;
}

std::optional<FormField> FormDocument::fieldAt(const std::string& path) const {
    auto steps = parse(path);
    if (!steps) return std::nullopt;
    return resolve(*steps);
}

OrderedJson* FormDocument::locate(const std::vector<Step>& steps, size_t upTo) {
    OrderedJson* at = &record_;
    for (size_t i = 0; i < upTo && i < steps.size(); ++i) {
        const Step& s = steps[i];
        if (s.isIndex) {
            if (!at->is_array() || s.index >= at->size()) return nullptr;
            at = &(*at)[s.index];
        } else {
            if (!at->is_object() || !at->contains(s.key)) return nullptr;
            at = &(*at)[s.key];
        }
    }
    return at;
}

const OrderedJson* FormDocument::locate(const std::vector<Step>& steps, size_t upTo) const { return const_cast<FormDocument*>(this)->locate(steps, upTo); }

const OrderedJson* FormDocument::at(const std::string& path) const {
    if (path.empty()) return &record_;
    auto steps = parse(path);
    return steps ? locate(*steps, steps->size()) : nullptr;
}

std::string FormDocument::textAt(const std::string& path) const {
    const OrderedJson* v = at(path);
    if (!v) return std::string();
    if (v->is_string()) return v->get<std::string>();
    if (v->is_boolean()) return v->get<bool>() ? "true" : "false";
    if (v->is_number()) return v->dump();
    return std::string();
}

size_t FormDocument::sizeAt(const std::string& path) const {
    const OrderedJson* v = at(path);
    return v && (v->is_array() || v->is_object()) ? v->size() : 0;
}

std::string FormDocument::pendingTextAt(const std::string& path) const {
    auto it = pending_.find(path);
    return it == pending_.end() ? std::string() : it->second;
}

// ---- blank values --------------------------------------------------------------------------------------------------------

OrderedJson FormDocument::blank(const FormField& f, int depth) const {
    const std::string& kind = f.kind;
    if (kind == "text" || kind == "reference" || kind == "expression") return std::string();
    if (kind == "number") {
        if (f.constraints.contains("min") && f.constraints["min"].is_number()) return f.constraints["min"];
        return 0;
    }
    if (kind == "formula") {
        if (f.constraints.contains("min") && f.constraints["min"].is_number()) return f.constraints["min"];
        return 0;
    }
    if (kind == "boolean") return false;
    if (kind == "enum") {
        if (f.constraints.contains("options") && f.constraints["options"].is_array() && !f.constraints["options"].empty()) return f.constraints["options"][0];
        return nullptr;
    }
    if (kind == "reference_list" || kind == "list") return OrderedJson::array();
    if (kind == "object") {
        if (f.constraints.contains("schema") && f.constraints["schema"].is_string()) return blankObject(f.constraints["schema"].get<std::string>(), depth + 1);
        return OrderedJson::object();
    }
    if (kind == "fixed_or_choice") {
        OrderedJson out = OrderedJson::object();
        if (f.constraints.contains("valueKind") && f.constraints["valueKind"].is_string()) {
            out["fixed"] =
                blank(synthesized(f.constraints["valueKind"].get<std::string>(), f.constraints.value("valueConstraints", OrderedJson::object())), depth + 1);
        } else {
            out["fixed"] = nullptr;
        }
        return out;
    }
    return nullptr;   // opaque, or a kind this form does not know: an empty value, to be written as JSON
}

OrderedJson FormDocument::blankObject(const std::string& schemaId, int depth) const {
    OrderedJson out = OrderedJson::object();
    const SchemaDefinition* schema = bundle_->schemas().find(schemaId);
    if (!schema || depth > kMaxBlankDepth) return out;
    for (const auto& f : schema->fields) {
        if (flagMember(f.constraints, "optional", false)) continue;
        out[f.id] = blank(toForm(f), depth);
    }
    return out;
}

Result<OrderedJson> FormDocument::blankRecord(const SchemaBundle& bundle, const std::string& schemaId, const std::string& id) {
    if (!bundle.schemas().find(schemaId)) return fail(ErrorCode::MissingReference, "no category named '" + schemaId + "' is defined");
    FormDocument scratch(std::shared_ptr<const SchemaBundle>(std::shared_ptr<const SchemaBundle>{}, &bundle), schemaId, OrderedJson::object());
    OrderedJson out = OrderedJson::object();
    out["id"] = id;
    const OrderedJson required = scratch.blankObject(schemaId, 0);   // kept in a local: iterating a temporary's items() would dangle
    for (const auto& [key, value] : required.items()) {
        if (key != "id") out[key] = value;
    }
    return out;
}

// ---- writing -------------------------------------------------------------------------------------------------------------

Result<void> FormDocument::setRecordId(const std::string& id) {
    if (!record_.is_object()) return fail(ErrorCode::InvalidOperation, "the record is not an object");
    record_["id"] = id;
    return {};
}

Result<void> FormDocument::set(const std::string& path, OrderedJson value) {
    auto steps = parse(path);
    if (!steps) return tl::unexpected<Error>(steps.error());
    if (steps->empty() || !resolve(*steps)) return fail(ErrorCode::InvalidOperation, "'" + path + "' is not part of this form", path);
    OrderedJson* parent = locate(*steps, steps->size() - 1);
    if (!parent) return fail(ErrorCode::InvalidOperation, "the part of the record holding '" + path + "' does not exist yet", path);
    const Step& last = steps->back();
    if (last.isIndex) {
        if (!parent->is_array() || last.index >= parent->size())
            return fail(ErrorCode::InvalidOperation, "there is no entry " + std::to_string(last.index), path);
        (*parent)[last.index] = std::move(value);
    } else {
        if (!parent->is_object()) return fail(ErrorCode::InvalidOperation, "'" + path + "' is not inside an object", path);
        (*parent)[last.key] = std::move(value);
    }
    pending_.erase(path);
    return {};
}

Result<void> FormDocument::setNumberText(const std::string& path, const std::string& text) {
    auto field = fieldAt(path);
    if (!field) return fail(ErrorCode::InvalidOperation, "'" + path + "' is not part of this form", path);
    if (field->kind != "number" && field->kind != "formula") return fail(ErrorCode::InvalidOperation, "'" + path + "' is not a number", path);
    // trim
    size_t a = text.find_first_not_of(" \t"), b = text.find_last_not_of(" \t");
    const std::string t = a == std::string::npos ? std::string() : text.substr(a, b - a + 1);
    if (t.empty()) {
        pending_.erase(path);
        if (field->kind == "formula") return set(path, std::string());   // an empty formula is reported by the check, not hidden
        auto steps = parse(path);
        if (steps && !steps->empty() && !steps->back().isIndex && field->optional) return erase(path);
        pending_[path] = text;
        return fail(ErrorCode::InvalidSchema, "enter a number", path);
    }
    char* end = nullptr;
    errno = 0;
    const double d = std::strtod(t.c_str(), &end);
    const bool numeric = end && *end == '\0' && errno == 0 && std::isfinite(d);
    if (!numeric) {
        if (field->kind == "formula") return set(path, t);   // a formula is text unless it is just a number
        pending_[path] = text;
        return fail(ErrorCode::InvalidSchema, "'" + t + "' is not a number", path);
    }
    const bool whole = t.find_first_of(".eE") == std::string::npos && std::fabs(d) < 9e15;
    return set(path, whole ? OrderedJson(static_cast<long long>(d)) : OrderedJson(d));
}

Result<void> FormDocument::setRaw(const std::string& path, const std::string& jsonText) {
    OrderedJson parsed;
    try {
        parsed = parseJson(jsonText);
    } catch (const std::exception& e) {
        pending_[path] = jsonText;
        return fail(ErrorCode::InvalidSchema, std::string("that is not valid JSON: ") + e.what(), path);
    }
    return set(path, std::move(parsed));
}

Result<void> FormDocument::erase(const std::string& path) {
    auto steps = parse(path);
    if (!steps) return tl::unexpected<Error>(steps.error());
    if (steps->empty() || !resolve(*steps)) return fail(ErrorCode::InvalidOperation, "'" + path + "' is not part of this form", path);
    OrderedJson* parent = locate(*steps, steps->size() - 1);
    if (!parent) return fail(ErrorCode::InvalidOperation, "nothing to remove at '" + path + "'", path);
    const Step& last = steps->back();
    if (last.isIndex) {
        if (!parent->is_array() || last.index >= parent->size())
            return fail(ErrorCode::InvalidOperation, "there is no entry " + std::to_string(last.index), path);
        parent->erase(parent->begin() + static_cast<long>(last.index));
    } else {
        if (!parent->is_object()) return fail(ErrorCode::InvalidOperation, "nothing to remove at '" + path + "'", path);
        parent->erase(last.key);
    }
    pending_.clear();   // entries shift: what was typed at an old position no longer belongs to it
    return {};
}

Result<void> FormDocument::add(const std::string& path) {
    auto steps = parse(path);
    if (!steps) return tl::unexpected<Error>(steps.error());
    auto field = steps->empty() ? std::nullopt : resolve(*steps);
    if (!field || steps->back().isIndex) return fail(ErrorCode::InvalidOperation, "'" + path + "' is not a member that can be added", path);
    OrderedJson* parent = locate(*steps, steps->size() - 1);
    if (!parent || !parent->is_object()) return fail(ErrorCode::InvalidOperation, "the part of the record holding '" + path + "' does not exist yet", path);
    if (parent->contains(steps->back().key)) return fail(ErrorCode::InvalidOperation, "'" + path + "' is already there", path);
    (*parent)[steps->back().key] = blank(*field, 0);
    return {};
}

Result<void> FormDocument::reset(const std::string& path) {
    auto steps = parse(path);
    if (!steps) return tl::unexpected<Error>(steps.error());
    auto field = steps->empty() ? std::nullopt : resolve(*steps);
    if (!field) return fail(ErrorCode::InvalidOperation, "'" + path + "' is not part of this form", path);
    return set(path, blank(*field, 0));
}

Result<void> FormDocument::append(const std::string& path) {
    auto steps = parse(path);
    if (!steps) return tl::unexpected<Error>(steps.error());
    auto field = steps->empty() ? std::nullopt : resolve(*steps);
    if (!field || (field->kind != "list" && field->kind != "reference_list")) return fail(ErrorCode::InvalidOperation, "'" + path + "' is not a list", path);
    OrderedJson* list = locate(*steps, steps->size());
    if (!list) {
        if (auto added = add(path); !added) return added;
        list = locate(*steps, steps->size());
    }
    if (!list || !list->is_array()) return fail(ErrorCode::InvalidOperation, "'" + path + "' does not hold a list", path);
    std::vector<Step> itemSteps = *steps;
    Step item;
    item.isIndex = true;
    item.index = list->size();
    itemSteps.push_back(item);
    auto itemField = resolve(itemSteps);
    if (!itemField) return fail(ErrorCode::InvalidOperation, "this list has no entry shape", path);
    list->push_back(blank(*itemField, 0));
    return {};
}

Result<void> FormDocument::move(const std::string& listPath, size_t from, size_t to) {
    auto steps = parse(listPath);
    if (!steps) return tl::unexpected<Error>(steps.error());
    OrderedJson* list = steps->empty() ? nullptr : locate(*steps, steps->size());
    if (!list || !list->is_array() || from >= list->size() || to >= list->size()) return fail(ErrorCode::InvalidOperation, "cannot move that entry", listPath);
    OrderedJson item = (*list)[from];
    list->erase(list->begin() + static_cast<long>(from));
    list->insert(list->begin() + static_cast<long>(to), std::move(item));
    pending_.clear();
    return {};
}

// ---- checking ------------------------------------------------------------------------------------------------------------

ValidationReport FormDocument::check(std::function<bool(const std::string&, const std::string&)> definitionExists) const {
    ValidationReport report = bundle_->check(schemaId_, record_, std::move(definitionExists));
    for (const auto& [path, text] : pending_) {
        report.push_back(makeIssue(Severity::Error, ValidationCategory::Structure, ErrorCode::InvalidSchema,
                                   "what was typed ('" + text + "') is not understood, so the stored value is unchanged", path));
    }
    return report;
}

size_t FormDocument::extraMemberCount() const {
    const SchemaDefinition* schema = bundle_->schemas().find(schemaId_);
    if (!schema || !record_.is_object()) return 0;
    size_t n = 0;
    for (const auto& [key, member] : record_.items()) {
        (void)member;
        if (key != "id" && !schema->field(key)) ++n;
    }
    return n;
}

} // namespace grimoire
