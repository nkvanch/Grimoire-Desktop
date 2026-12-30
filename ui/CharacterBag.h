#pragma once

#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>

class CharacterViewModel;

// The open character's bag: what it owns and wears, attunement, coins, loadouts, an item made the person's own or with its choices picked, the items of
// the library to add, and the equipment choices of creation. QML reaches it as character.bag.
class CharacterBag : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // every owned copy, worn first: {instanceId, itemId, name, kind, quantity, worn, attuned, needsAttunement, stackable, infusion}
    Q_PROPERTY(QVariantList inventory READ inventory NOTIFY changed)
    Q_PROPERTY(QVariantMap coins READ coins NOTIFY changed)
    Q_PROPERTY(int attunedCount READ attunedCount NOTIFY changed)
    Q_PROPERTY(int attunementLimit READ attunementLimit NOTIFY changed)
    // what a class that infuses items knows: {shown, infused, capacity, limit, choosing, known: [{id, name, description, level, itemType, applied,
    // asksDamageType, instanceId, place, ready}], learnable: [{id, name, description, level, itemType, applied}]}
    Q_PROPERTY(QVariantMap infusions READ infusions NOTIFY changed)
    // the saved loadouts, so the bag's list follows saving and deleting (it was a method, which a list cannot bind to)
    Q_PROPERTY(QVariantList loadouts READ loadouts NOTIFY changed)

public:
    explicit CharacterBag(CharacterViewModel& vm);

    QVariantList inventory() const { return inventory_; }
    QVariantMap coins() const { return coins_; }
    int attunedCount() const { return attunedCount_; }
    int attunementLimit() const { return attunementLimit_; }
    QVariantMap infusions() const { return infusions_; }
    // works the properties out again for the open character `entity` (the view model's refresh())
    void refresh(const grimoire::OrderedJson& entity);

    Q_INVOKABLE void equip(const QString& itemId, const QString& instanceId);
    Q_INVOKABLE void unequip(const QString& itemId, const QString& instanceId);
    Q_INVOKABLE void toggleAttunement(const QString& itemId, const QString& instanceId);
    Q_INVOKABLE void addItem(const QString& itemId);
    Q_INVOKABLE void removeItem(const QString& itemId, const QString& instanceId);
    Q_INVOKABLE void changeQuantity(const QString& itemId, int delta, const QString& instanceId);
    // learning an infusion, giving it up, taking another in its place, and putting it on an owned item (core rules/Infusions.h)
    Q_INVOKABLE void learnInfusion(const QString& infusionId);
    Q_INVOKABLE void forgetInfusion(const QString& infusionId);
    Q_INVOKABLE void swapInfusion(const QString& infusionId, const QString& otherId);
    Q_INVOKABLE void infuseItem(const QString& instanceId, const QString& infusionId, const QString& damageType);
    // the owned copies (their `instanceId`) of the kind an infusion says it goes on (core infusionFits)
    Q_INVOKABLE QStringList fittingItems(const QString& itemType) const;
    Q_INVOKABLE void takeInfusionOff(const QString& instanceId);
    // sets one kind of coin ("pp", "gp", "ep", "sp", "cp")
    Q_INVOKABLE void setCoin(const QString& kind, int amount);

    // An equipment option that itself carries an itemFilter (e.g. "two martial weapons") is not taken through
    // resolvePending — it needs a second item-id selection the "pick" mode's contract doesn't carry. Mirrors mobile's own
    // separate resolveEquipmentChoice (src/engine/leveling.ts).
    Q_INVOKABLE void resolveEquipmentChoice(const QString& choiceId, const QString& optionId, const QStringList& itemSelections);
    // the equipment step (CRE-10): give a choice up, take it back, give up every one still waiting; extra gear on top of what the class gives, listed as
    // [{instanceId, itemId, name}] and taken back by its copy; and a simple custom item, made once in the person's library (returns its id, "" for no name)
    Q_INVOKABLE void skipEquipment(const QString& choiceId);
    Q_INVOKABLE void reopenEquipment(const QString& choiceId);
    Q_INVOKABLE void skipRemainingEquipmentChoices();
    Q_INVOKABLE void addAdditionalEquipment(const QString& itemId);
    Q_INVOKABLE void removeAdditionalEquipment(const QString& instanceId);
    Q_INVOKABLE QVariantList additionalEquipment() const;
    Q_INVOKABLE QString createSimpleItem(const QString& name, const QString& properties, const QString& description);
    // an owned item made the person's own: what the pop-up starts with ({found, name, description, effects: [{key, label, operation, value}], usesMaximum, usesRecharge}),
    // and saving it: `values` holds {name, description, effects: {key: number}, usesMaximum, usesRecharge}. The item is copied into the person's library under a new
    // id and the copy takes the place of the one held (a step Undo takes back); returns why nothing was done, "" when it was. The item it was copied from is not changed.
    Q_INVOKABLE QVariantMap itemForCustomizing(const QString& itemId) const;
    Q_INVOKABLE QString customizeItem(const QString& instanceId, const QVariantMap& values);
    // What the rules of an item leave to its owner, on this copy: its base armor, its base weapon, its ammunition's kind, its +1/+2/+3 ({bases,
    // weapons, ammoKinds, bonuses: [{id, label}], and baseArmor, baseWeapon, ammoKind, magicBonus as picked}; empty lists when nothing is open). The
    // pick, a step of its own, takes all four ({baseArmor, baseWeapon, ammoKind, magicBonus}; empty or 0: none).
    Q_INVOKABLE QVariantMap itemChoiceOptions(const QString& instanceId) const;
    Q_INVOKABLE QString setItemChoices(const QString& instanceId, const QVariantMap& choices);

    // ── loadouts (G07): a named snapshot of what's worn and prepared ──
    Q_INVOKABLE void saveLoadout(const QString& name);
    // [{id, name, itemCount, spellCount, createdAt}]
    QVariantList loadouts() const;
    Q_INVOKABLE void applyLoadout(const QString& loadoutId);
    Q_INVOKABLE void deleteLoadout(const QString& loadoutId);

    // "what would happen if" (G04), without touching the live character; confirming calls equip or unequip
    Q_INVOKABLE QVariantList previewEquip(const QString& itemId, const QString& instanceId) const;
    Q_INVOKABLE QVariantList previewUnequip(const QString& itemId, const QString& instanceId) const;
    // items of the library for the ruleset that match a search by name: [{id, name, kind, cost}], at most 60
    Q_INVOKABLE QVariantList findItems(const QString& query) const;
    // findItems, narrowed to items satisfying a starting-equipment itemFilter constraint (category/weaponClass/weaponRange;
    // pass empty strings for whichever the constraint didn't set), then filtered by `query` the same way
    Q_INVOKABLE QVariantList findItemsMatching(const QString& category, const QString& weaponClass, const QString& weaponRange, const QString& query) const;

signals:
    void changed();   // whenever the view model's changes

private:
    void infusionStep(const char* label, const std::function<grimoire::SheetResult(grimoire::CharacterDocument&, const grimoire::ItemCatalog*)>& change);
    void toggleAttunementWith(const QString& itemId, const QString& instanceId, bool overrule);

    CharacterViewModel& vm_;   // the open character and its steps
    QVariantList inventory_;
    QVariantMap coins_, infusions_;
    int attunedCount_ = 0, attunementLimit_ = 3;
};
