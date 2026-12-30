# The engine, one library per layer of docs/architecture/ARCHITECTURE_CONSTITUTION_v1.0.md. A library links only the layers below it, so the
# dependency direction (Law A) is what CMake builds, and the *_links programs at the end fail to link when a layer uses a symbol from above.
# Folder = layer: tools/architecture/layers.json names the same folders.

# L1, the universal kernel: schemas, serialization, the state service, dice, packages. Knows no game.
add_library(grimoire_kernel STATIC
    dice/Dice.cpp
    homebrew/GenericPackage.cpp
    homebrew/ImportReview.cpp
    homebrew/PackCatalog.cpp
    homebrew/PackageImport.cpp
    homebrew/PackagePermissions.cpp
    homebrew/Pictures.cpp
    io/CanonicalJson.cpp
    io/CharacterDocument.cpp
    io/PackVerifier.cpp
    io/Sha256.cpp
    io/Versions.cpp
    schema/ChoiceOutputs.cpp
    schema/Expression.cpp
    schema/FieldKinds.cpp
    schema/FormDocument.cpp
    schema/Mechanics.cpp
    schema/Requirements.cpp
    schema/RulesetDeclaration.cpp
    schema/DmSide.cpp
    schema/Schema.cpp
    schema/SchemaBundle.cpp
    schema/SchemaRegistry.cpp
    state/DependencyLock.cpp
    state/IdSource.cpp
    state/KernelInvariants.cpp
    state/RevisionStore.cpp
    state/StateService.cpp
)
target_include_directories(grimoire_kernel PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_features(grimoire_kernel PUBLIC cxx_std_20)
target_link_libraries(grimoire_kernel PUBLIC nlohmann_json::nlohmann_json tl::expected PRIVATE monocypher)
if(GRIMOIRE_JSON_CHECKS)
    target_sources(grimoire_kernel PRIVATE io/JsonChecks.cpp)   # what a failed check does (io/JsonChecks.h)
    if(WIN32)
        target_link_libraries(grimoire_kernel PRIVATE Dbghelp)   # the names of the calls that led to it
    endif()
endif()

# L2, reusable mechanics: each takes its policy as an argument.
add_library(grimoire_mechanics STATIC
    mechanics/ChoiceLedger.cpp
    mechanics/Loadout.cpp
    mechanics/ManualOverrides.cpp
    mechanics/Overrule.cpp
    mechanics/PointAllocation.cpp
    mechanics/Recharge.cpp
    mechanics/Stacking.cpp
    mechanics/Timed.cpp
)
target_link_libraries(grimoire_mechanics PUBLIC grimoire_kernel)

# L3, the D&D 5e ruleset: rules, content lookups, live play, homebrew drafts.
add_library(grimoire_dnd5e STATIC
    ruleset/KnownRulesets.cpp
    ruleset/dnd5e/Dnd5eOperations.cpp
    ruleset/dnd5e/Dnd5eRulesets.cpp
    ruleset/dnd5e/Dnd5eFacts.cpp
    ruleset/dnd5e/Dnd5eSchemas.cpp
    ruleset/dnd5e/Dnd5eSchemasV2.cpp
    ruleset/dnd5e/Migration.cpp
    ruleset/dnd5e/MulticlassPrerequisites.cpp
    ruleset/dnd5e/Ruleset5e.cpp
    ruleset/dnd5e/SpellProgression.cpp
    ruleset/dnd5e/content/Items.cpp
    ruleset/dnd5e/homebrew/BuiltInCategories.cpp
    ruleset/dnd5e/homebrew/Homebrew.cpp
    ruleset/dnd5e/homebrew/ItemEdit.cpp
    ruleset/dnd5e/homebrew/Preview.cpp
    ruleset/dnd5e/live/Campaign.cpp
    ruleset/dnd5e/live/CampaignMarkdown.cpp
    ruleset/dnd5e/live/CampaignPages.cpp
    ruleset/dnd5e/live/CharacterVitals.cpp
    ruleset/dnd5e/live/DmChallenge.cpp
    ruleset/dnd5e/live/Encounter.cpp
    ruleset/dnd5e/live/EncounterBridge.cpp
    ruleset/dnd5e/live/MonsterRecharge.cpp
    ruleset/dnd5e/live/Packets.cpp
    ruleset/dnd5e/live/PreparedFight.cpp
    ruleset/dnd5e/live/RoomAddress.cpp
    ruleset/dnd5e/live/SealedTransport.cpp
    ruleset/dnd5e/live/SessionPrep.cpp
    ruleset/dnd5e/live/TableView.cpp
    ruleset/dnd5e/live/RoomReplica.cpp
    ruleset/dnd5e/live/RoomReducer.cpp
    ruleset/dnd5e/live/SessionHost.cpp
    ruleset/dnd5e/live/SessionPeerClient.cpp
    ruleset/dnd5e/rules/AbilityGeneration.cpp
    ruleset/dnd5e/rules/Background.cpp
    ruleset/dnd5e/rules/Cards.cpp
    ruleset/dnd5e/rules/CharacterDiagnostics.cpp
    ruleset/dnd5e/rules/CharacterInfo.cpp
    ruleset/dnd5e/rules/CharacterText.cpp
    ruleset/dnd5e/rules/ChoiceChains.cpp
    ruleset/dnd5e/rules/Choices.cpp
    ruleset/dnd5e/rules/Companion.cpp
    ruleset/dnd5e/rules/ContentRefs.cpp
    ruleset/dnd5e/rules/Creation.cpp
    ruleset/dnd5e/rules/CustomFeatures.cpp
    ruleset/dnd5e/rules/DefinitionRevisions.cpp
    ruleset/dnd5e/rules/DependencyLockRules.cpp
    ruleset/dnd5e/rules/EffectPipeline.cpp
    ruleset/dnd5e/rules/Exploration.cpp
    ruleset/dnd5e/rules/FeatureModes.cpp
    ruleset/dnd5e/rules/Favorites.cpp
    ruleset/dnd5e/rules/FormulaScope.cpp
    ruleset/dnd5e/rules/HeroicInspiration.cpp
    ruleset/dnd5e/rules/HitPointPlaceholder.cpp
    ruleset/dnd5e/rules/Hitpoints.cpp
    ruleset/dnd5e/rules/Infusions.cpp
    ruleset/dnd5e/rules/ItemCustomize.cpp
    ruleset/dnd5e/rules/Leveling.cpp
    ruleset/dnd5e/rules/Marks.cpp
    ruleset/dnd5e/rules/Monster.cpp
    ruleset/dnd5e/rules/MulticlassRules.cpp
    ruleset/dnd5e/rules/AbilityBonuses.cpp
    ruleset/dnd5e/rules/OlderCharacter.cpp
    ruleset/dnd5e/rules/OriginPicks.cpp
    ruleset/dnd5e/rules/SpeciesPicks.cpp
    ruleset/dnd5e/rules/BrowseFacts.cpp
    ruleset/dnd5e/rules/OptionLists.cpp
    ruleset/dnd5e/rules/Overrides.cpp
    ruleset/dnd5e/rules/PointBuy.cpp
    ruleset/dnd5e/rules/Portrait.cpp
    ruleset/dnd5e/rules/PreparedSpells.cpp
    ruleset/dnd5e/rules/Projection.cpp
    ruleset/dnd5e/rules/RecordOverlay.cpp
    ruleset/dnd5e/rules/RequestChanges.cpp
    ruleset/dnd5e/rules/ResourceGift.cpp
    ruleset/dnd5e/rules/Rest.cpp
    ruleset/dnd5e/rules/RuleProfiles.cpp
    ruleset/dnd5e/rules/RulesetChange.cpp
    ruleset/dnd5e/rules/SampleCharacter.cpp
    ruleset/dnd5e/rules/Sheet.cpp
    ruleset/dnd5e/rules/Simulate.cpp
    ruleset/dnd5e/rules/SpellBrowse.cpp
    ruleset/dnd5e/rules/SpellSlots.cpp
    ruleset/dnd5e/rules/StateRules.cpp
    ruleset/dnd5e/rules/Summons.cpp
    ruleset/dnd5e/rules/Transformation.cpp
    ruleset/dnd5e/rules/WeaponMastery.cpp
    ruleset/dnd5e/rules/ToolsAndLanguages.cpp
    ruleset/dnd5e/rules/WildShape.cpp
)
target_link_libraries(grimoire_dnd5e PUBLIC grimoire_mechanics PRIVATE monocypher)

# Application services without a window: the composition roots and the SQLite stores.
add_library(grimoire_services STATIC
    app/AppRulesets.cpp
    app/AppSchemas.cpp
    app/Backup.cpp
    app/CampaignContent.cpp
    app/PackManagement.cpp
    storage/CharacterStore.cpp
    storage/HomebrewLibrary.cpp
    storage/HomebrewStoreRegistry.cpp
)
target_link_libraries(grimoire_services PUBLIC grimoire_dnd5e PRIVATE sqlite3)
if(UNIX)
    target_link_libraries(grimoire_services PRIVATE ${CMAKE_DL_LIBS} pthread)
endif()

# Everything above, under the name the window and the tests link.
add_library(grimoire_core INTERFACE)
target_link_libraries(grimoire_core INTERFACE grimoire_services)

add_subdirectory(prototype)

# Link-time proof of the layering: each program is an empty main() with one layer linked whole (every object file, not only the referenced
# ones) on top of the layers below it. A kernel file that calls into the ruleset, or a ruleset file that calls a store, is an unresolved symbol here.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/empty_main.cpp "int main() { return 0; }\n")
    foreach(layer kernel mechanics dnd5e)
        add_executable(grimoire_${layer}_links ${CMAKE_CURRENT_BINARY_DIR}/empty_main.cpp)
        target_link_libraries(grimoire_${layer}_links PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,grimoire_${layer}>")
        add_dependencies(grimoire_core grimoire_${layer}_links)
    endforeach()
else()
    message(STATUS "CMake older than 3.24: the layer link checks are not built")
endif()
