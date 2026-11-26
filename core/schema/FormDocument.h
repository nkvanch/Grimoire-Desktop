#pragma once

#include "core/schema/SchemaBundle.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// One field as a form needs to know it. The kind and constraints are the schema's own, untranslated: a renderer chooses a
// widget by `kind` and reads the limits (options, min, max, itemSchema, ...) from `constraints`.
struct FormField {
    std::string id;
    std::string label;      // the schema's label, or the id
    std::string kind;
    bool optional = false;
    std::string level = "basic";   // the first view that shows it: "basic", "advanced" or "expert" (ADR-008)
    OrderedJson constraints = OrderedJson::object();
};

// How far in a view a field is shown: basic 0, advanced 1, expert 2. A view shows the fields at or below its own rank. Anything else counts as basic.
int viewRank(const std::string& view);
bool shownIn(const FormField& field, const std::string& view);

// A record being edited through its schema. It holds the whole record as JSON and changes only the members a person edits,
// so members the schema does not list (and anything the form does not understand) stay exactly as they were. Nothing here
// knows what a category is for: the schema, the field kinds and the mechanic registry say everything.
//
// Paths address a value inside the record: "health.hitDie", "casting[0].ability.fixed". They are the same paths that
// validation reports, so an issue can be shown at the field it is about.
class FormDocument {
public:
    FormDocument(std::shared_ptr<const SchemaBundle> bundle, std::string schemaId, OrderedJson record);

    // A new record of a category: `id` and every required field, filled with a value of the right kind (which may not yet
    // satisfy the schema; checking says what is left to do).
    static Result<OrderedJson> blankRecord(const SchemaBundle& bundle, const std::string& schemaId, const std::string& id);

    const std::string& schemaId() const { return schemaId_; }
    const OrderedJson& record() const { return record_; }
    const SchemaBundle& bundle() const { return *bundle_; }
    bool schemaKnown() const;

    // ---- describing --------------------------------------------------------------------------------------------------
    std::string labelOf(const std::string& schemaId) const;   // the category's label, or its id
    std::vector<FormField> fieldsOf(const std::string& schemaId) const;
    // the field a path addresses (a list item, the "fixed" of a fixed-or-choice, ... included); nothing if the path is not
    // part of the form
    std::optional<FormField> fieldAt(const std::string& path) const;
    // The fields of the record's own schema that this view does not show but that hold a value other than a blank one (ADR-008, UX-003): the settings that
    // are in use out of sight, so the view can say so. Nothing is changed by looking.
    std::vector<std::string> hiddenInUse(const std::string& view) const;
    // the ids of the choices the record itself offers (its `choices` list), for a fixed-or-choice field to point at
    std::vector<std::string> choiceIds() const;

    // ---- reading -----------------------------------------------------------------------------------------------------
    const OrderedJson* at(const std::string& path) const;   // nullptr when absent
    std::string textAt(const std::string& path) const;      // a scalar as the text a person edits; "" when absent or null
    size_t sizeAt(const std::string& path) const;           // entries of a list, members of an object; 0 when absent
    // the text typed into a number field that was not a number (and so was not stored), if any
    std::string pendingTextAt(const std::string& path) const;

    // ---- writing (each returns why it could not, and leaves the record as it was) ------------------------------------
    // The record's identity is the one member every record has whatever its category; it is not a schema field.
    Result<void> setRecordId(const std::string& id);
    Result<void> set(const std::string& path, OrderedJson value);
    Result<void> setNumberText(const std::string& path, const std::string& text);   // number, or formula (a number or an expression)
    Result<void> setRaw(const std::string& path, const std::string& jsonText);      // any value, written as JSON
    Result<void> erase(const std::string& path);                                    // an optional member, or a list entry
    Result<void> add(const std::string& path);                                      // an absent member, given a blank value
    Result<void> reset(const std::string& path);                                    // a value made blank again (for its kind)
    Result<void> append(const std::string& path);                                   // a blank entry at the end of a list
    Result<void> move(const std::string& listPath, size_t from, size_t to);

    // ---- checking ----------------------------------------------------------------------------------------------------
    // What a package import would say about this record, plus text typed into a number field that is not a number.
    ValidationReport check(std::function<bool(const std::string&, const std::string&)> definitionExists = nullptr) const;
    // members at the top of the record the schema does not list (kept, never interpreted); `id` is not counted
    size_t extraMemberCount() const;

private:
    struct Step {
        bool isIndex = false;
        std::string key;
        size_t index = 0;
    };
    static Result<std::vector<Step>> parse(const std::string& path);
    std::optional<FormField> resolve(const std::vector<Step>& steps) const;
    OrderedJson* locate(const std::vector<Step>& steps, size_t upTo);
    const OrderedJson* locate(const std::vector<Step>& steps, size_t upTo) const;
    OrderedJson blank(const FormField& field, int depth) const;
    OrderedJson blankObject(const std::string& schemaId, int depth) const;

    std::shared_ptr<const SchemaBundle> bundle_;
    std::string schemaId_;
    OrderedJson record_;
    std::map<std::string, std::string> pending_;
};

} // namespace grimoire
