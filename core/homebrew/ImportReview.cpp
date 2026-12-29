#include "core/homebrew/ImportReview.h"

#include <algorithm>

namespace grimoire {

bool documentMentions(const OrderedJson& document, const std::string& id) {
    if (document.is_string()) return document.get<std::string>() == id;
    if (document.is_array()) {
        for (const auto& x : document) {
            if (documentMentions(x, id)) return true;
        }
    } else if (document.is_object()) {
        for (auto it = document.begin(); it != document.end(); ++it) {
            if (documentMentions(it.value(), id)) return true;
        }
    }
    return false;
}

// ── the review ────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

std::string keyOf(const std::string& type, const std::string& id) { return type + ":" + id; }

} // namespace

ImportReview::ImportReview(std::string packText, std::set<std::string> knownRulesets, ImportRegistry& registry, NewIdFn newIdFor, GenericCheck generic,
                           GenericDescribes described, bool ownBackup)
    : text_(std::move(packText)), known_(std::move(knownRulesets)), registry_(registry), newIdFor_(std::move(newIdFor)), generic_(std::move(generic)),
      described_(std::move(described)), ownBackup_(ownBackup) {
    preview_ = previewPackage(
        text_, registry_.categories(), known_, [this](const std::string& type, const std::string& id) { return registry_.load(type, id); },
        [this](const std::string& type, const std::string& id) { return registry_.isOfficial(type, id); }, generic_, described_, ownBackup_);
    seen_ = fingerprint();
}

std::map<std::string, std::string> ImportReview::fingerprint() const {
    std::map<std::string, std::string> out;
    for (const auto& e : preview_.entries) {
        const auto held = registry_.load(e.type, e.id());
        out[keyOf(e.type, e.id())] = held ? held->dump() : std::string();
    }
    return out;
}

void ImportReview::choose(const std::string& key, ImportChoice choice) {
    if (state_ != State::Reviewing) return;
    auto it = choices_.find(key);
    const ImportChoice before = it != choices_.end() ? it->second : ImportChoice::KeepLocal;
    if (before != choice) acknowledged_ = false;   // an acknowledgement belongs to the selection it was given for
    choices_[key] = choice;
}

void ImportReview::chooseAll(ImportChoice choice) {
    for (const auto& c : preview_.conflicts) choose(keyOf(c.type, c.id), choice);
}

ImportChoice ImportReview::choiceFor(const std::string& key) const {
    auto it = choices_.find(key);
    return it != choices_.end() ? it->second : ImportChoice::KeepLocal;
}

bool ImportReview::categoryCopied(const std::string& type) const {
    return std::any_of(preview_.conflicts.begin(), preview_.conflicts.end(),
                       [&](const PackageConflictRow& c) { return c.type == "schema" && c.id == type && choiceFor(keyOf(c.type, c.id)) == ImportChoice::Copy; });
}

ImportPlan ImportReview::plan() const { return planImport(preview_, registry_.categories(), choices_, newIdFor_); }

std::vector<ReplacementInUse> ImportReview::replacementsInUse() const {
    std::vector<ReplacementInUse> out;
    for (const auto& c : preview_.conflicts) {   // one whose category is copied goes under the copy (planImport): it replaces nothing
        if (choiceFor(keyOf(c.type, c.id)) != ImportChoice::Replace || categoryCopied(c.type)) continue;
        auto users = registry_.usedBy(c.type, c.id);
        if (users.empty()) continue;
        out.push_back(ReplacementInUse{c.type, c.id, c.localName, std::move(users)});
    }
    return out;
}

bool ImportReview::needsAcknowledgement() const { return !acknowledged_ && !replacementsInUse().empty(); }

void ImportReview::cancel() {
    if (state_ == State::Reviewing) state_ = State::Cancelled;
}

// The registry moved on since the review began: read the file again against it, keep the decisions that still mean something.
void ImportReview::refresh() {
    preview_ = previewPackage(
        text_, registry_.categories(), known_, [this](const std::string& type, const std::string& id) { return registry_.load(type, id); },
        [this](const std::string& type, const std::string& id) { return registry_.isOfficial(type, id); }, generic_, described_, ownBackup_);
    std::map<std::string, ImportChoice> kept;
    for (const auto& c : preview_.conflicts) {
        const std::string key = keyOf(c.type, c.id);
        auto it = choices_.find(key);
        if (it != choices_.end()) kept[key] = it->second;
    }
    choices_ = std::move(kept);
    acknowledged_ = false;
    seen_ = fingerprint();
}

ImportReview::Result ImportReview::confirm() {
    Result r;
    if (state_ == State::Committed) {
        r = last_;
        r.outcome = Outcome::AlreadyCommitted;
        return r;
    }
    if (state_ == State::Cancelled) {
        r.outcome = Outcome::NotReviewing;
        r.message = "This review was cancelled; nothing was imported.";
        return r;
    }
    if (committing_) {
        r.outcome = Outcome::InProgress;
        r.message = "The import is already being saved.";
        return r;
    }
    if (blocked()) {
        r.outcome = Outcome::Blocked;
        r.message = "This file can't be imported.";
        return r;
    }
    if (fingerprint() != seen_) {
        refresh();
        r.outcome = Outcome::Stale;
        r.message = "The library changed while this review was open. It has been read again; check it and confirm again.";
        return r;
    }
    if (needsAcknowledgement()) {
        r.outcome = Outcome::NeedsAcknowledgement;
        r.message = "Replacing something that characters or campaigns use needs your confirmation first.";
        return r;
    }

    // the plan names its copies here, once; what is written is exactly this plan
    const ImportPlan plan = planImport(preview_, registry_.categories(), choices_, newIdFor_);

    std::vector<std::pair<std::string, OrderedJson>> records;
    for (const auto& e : plan.toSave) {
        records.emplace_back(e.type, e.item);
        if (e.resolution == "copy") ++r.copies;
        if (e.resolution == "replace") ++r.replaced;
    }
    for (const auto& e : plan.skipped) {
        if (e.resolution == "keep_local") ++r.keptLocal;
    }
    for (const auto& e : plan.skipped) {
        if (e.resolution == "identical") ++r.identical;   // not preview_.identical: those of a copied category were saved
    }
    r.saved = static_cast<int>(plan.toSave.size());

    committing_ = true;
    try {
        registry_.saveAll(records);
    } catch (const std::exception& e) {
        committing_ = false;
        Result failed;
        failed.outcome = Outcome::Failed;
        failed.message = std::string("Import failed, nothing was changed: ") + e.what();
        return failed;
    }
    committing_ = false;
    state_ = State::Committed;

    std::string packageNote;
    // G17: track which records arrived together as one package, so they can be listed/removed as a group later.
    // Keyed by the package's own packageId (empty for a parsed pack that has none -- recordPackage is then a no-op).
    OrderedJson itemRefs = OrderedJson::array();
    const auto list = [&](const PlanEntry& e, bool shared) {
        const auto it = preview_.included.find(e.type + ":" + e.originalId);
        OrderedJson ref = OrderedJson::object();
        ref["type"] = e.type;
        ref["id"] = e.finalId;
        ref["included"] = it != preview_.included.end() ? it->second : std::string("selected");
        if (shared) ref["shared"] = true;
        itemRefs.push_back(ref);
    };
    for (const auto& e : plan.toSave) list(e, false);
    for (const auto& e : plan.skipped)
        if (e.resolution == "identical") list(e, true);
    // the records are saved by now, so nothing here may leave without saying so: a package id that is not text is read as none, and a group that could
    // not be recorded is reported beside the import, which did happen
    try {
        registry_.recordPackage(textMember(preview_.pack, "packageId"), preview_.name, itemRefs, preview_.version, preview_.author);
    } catch (const std::exception& e) {
        packageNote = std::string(" They could not be listed together as one package (") + e.what() + "), so they can be removed only one by one.";
    }

    std::string message = "Imported " + std::to_string(r.saved) + (r.saved == 1 ? " item" : " items");
    if (r.copies > 0) message += ", " + std::to_string(r.copies) + " as new copies";
    if (r.replaced > 0) message += ", " + std::to_string(r.replaced) + " replaced";
    if (r.keptLocal > 0) message += ", " + std::to_string(r.keptLocal) + " kept local (skipped)";
    if (r.identical > 0) message += ", " + std::to_string(r.identical) + " already installed (skipped)";
    message += "." + packageNote;
    r.outcome = Outcome::Committed;
    r.message = message;
    last_ = r;
    return r;
}

}   // namespace grimoire
