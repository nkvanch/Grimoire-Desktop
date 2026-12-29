#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/ruleset/dnd5e/rules/DefinitionRevisions.h"
#include "core/state/RevisionStore.h"
#include "core/app/AppSchemas.h"

#include <QObject>
#include <QVariantList>

#include <map>
#include <memory>
#include <vector>

// What every window part shares: the content packs that ship with the program (verified before use), and the person's own homebrew
// library laid over them. A change to the library is announced so a character sheet recomputes against it.
class ContentService : public QObject {
    Q_OBJECT
public:
    static ContentService& instance();
    // a ruleset's monsters, and the person's own that fit it, whose name holds `query` (all for an empty one), easiest first, at most 60:
    // [{id, name, cr, info, stats}]
    static QVariantList monsterSearch(const QString& query, const QString& rulesetId);
    // where a homebrew record's creator says it comes from: {name, link}, or empty. A pack can come from anyone, so only a web address is kept as a link.
    static QVariantMap originOf(const grimoire::OrderedJson& record);

    grimoire::ItemCatalog& catalog() { return catalog_; }
    grimoire::HomebrewStore* library() { return library_.get(); }
    const QString& problem() const { return problem_; }

    // Re-reads the library into the catalog after records were saved, removed or imported.
    void reloadHomebrew();
    // The stored records of a type (empty = every type) that are offered: all but those carried only by packages that are switched off (PACK-MGMT-001).
    // A switched-off package's records stay stored and can be listed from the library; they are not in the catalog, the pickers or the schemas.
    std::vector<grimoire::HomebrewRecord> offered(const std::string& type = std::string()) const;

    // The schema registries every generic check and form uses: the built-in schemas plus the categories the person has
    // defined (records of type "schema" in the library). Immutable; it is rebuilt, never changed, whenever the stored
    // definitions differ from the ones it was built from, so a caller keeps a consistent snapshot for as long as it holds it.
    std::shared_ptr<const grimoire::SchemaBundle> schemas();
    // The stored category definitions (schema JSON), in a stable order.
    std::vector<grimoire::OrderedJson> installedSchemas() const;
    void announce() {
        ++generation_;
        emit contentChanged();
    }

    // The catalog to resolve one character with (MIG-018 step 3). A character that is not pinned, or whose pinned definitions are all what is installed,
    // is resolved with the installed catalog itself. One whose pinned revisions differ is resolved with a private copy of it with those revisions laid
    // over, so editing or updating content never changes it; a revision that cannot be found or does not match its hash is listed in `issues` and that
    // definition is used as installed. Reads the revisions, writes nothing. The result is kept until the installed content or the character's lock changes.
    struct Resolution {
        std::shared_ptr<const grimoire::ItemCatalog> catalog;   // never null
        std::vector<grimoire::ResolutionIssue> issues;
        bool pinned = false;
        bool exact = true;   // nothing in it was used as installed for want of the pinned revision
    };
    Resolution resolveFor(const grimoire::OrderedJson& entity, const grimoire::RevisionStore& revisions);
    Resolution sharedResolution();   // the installed catalog, for a character that is not open

    // Whether the automatic operations named may run for this character (the revisions of the operations and the pinned content they read), for code that
    // computes from a character without a step of its own: a combatant made from a party member. Reads only.
    grimoire::OperationCheck checkOperationsFor(const grimoire::OrderedJson& entity, const std::vector<std::string>& operations,
                                                const grimoire::RevisionStore& revisions);

signals:
    void contentChanged();
    // a kept character was changed by something other than its own open sheet (a ruling given from the tracker): a sheet that has it open reloads it
    void characterChangedElsewhere(const QString& id);

private:
    ContentService();
    void loadPacks();

    grimoire::ItemCatalog catalog_;
    unsigned generation_ = 0;   // changes whenever the installed content may have
    std::map<std::string, Resolution> resolutions_;
    std::unique_ptr<grimoire::HomebrewStore> library_;
    QString problem_;
    std::shared_ptr<const grimoire::SchemaBundle> schemas_;
    std::string schemasBuiltFrom_;   // what the stored definitions looked like when schemas_ was built
};
