# The desktop window. Built only when Qt 6 is available:
#   cmake -S . -B build-ui -DGRIMOIRE_BUILD_UI=ON -DCMAKE_PREFIX_PATH=D:/Dev/Qt/6.8.3/msvc2022_64
find_package(Qt6 6.5 REQUIRED COMPONENTS Quick QuickControls2 Network Test)
qt_standard_project_setup(REQUIRES 6.5)

# C4702 (unreachable code) is raised from inside Qt's own headers (qvariant.h, qmetatype.h, qjsengine.h) when their templates are
# compiled for our types: at code generation, where marking Qt's folders as system headers does not reach.
if(MSVC)
    add_compile_options(/wd4702)
endif()

# What the window is made of: compiled once, as the library below, for the application and both test programs.
set(GRIMOIRE_UI_SOURCES
    AppContext.cpp
    AppContext.h
    AppSettings.cpp
    AppSettings.h
    BackupViewModel.cpp
    BackupViewModel.h
    CharacterBag.cpp
    CharacterBag.h
    CharacterCreation.cpp
    CharacterCreation.h
    CharacterEdits.cpp
    CharacterEdits.h
    CharacterPlay.cpp
    CharacterPlay.h
    CharacterProgression.cpp
    CharacterProgression.h
    CharacterRules.cpp
    CharacterRules.h
    CharacterSpells.cpp
    CharacterSpells.h
    CharacterVersions.cpp
    CharacterVersions.h
    CharacterViewModel.cpp
    CharacterViewModel.h
    CharacterViewModelCampaigns.cpp
    CharacterViewModelExploration.cpp
    CharacterViewModelParts.h
    CharacterViewModelRules.cpp
    CharacterViewModelStore.cpp
    ContentService.cpp
    ContentService.h
    GenericFormModel.cpp
    GenericFormModel.h
    HomebrewViewModel.cpp
    HomebrewViewModel.h
    KeptCharacters.cpp
    KeptCharacters.h
    LibraryViewModel.cpp
    LibraryViewModel.h
    PreparedPicture.cpp
    PreparedPicture.h
    EncounterViewModel.cpp
    EncounterViewModel.h
    CampaignPagesModel.cpp
    CampaignPagesModel.h
    TextFile.cpp
    TextFile.h
    MonsterText.cpp
    MonsterText.h
    MonsterImport.cpp
    MonsterImport.h
    CampaignPictures.cpp
    CampaignPictures.h
    CampaignViewModel.cpp
    CampaignViewModel.h
    TableScreenModel.cpp
    TableScreenModel.h
    LiveSession.cpp
    LiveSession.h
    KeptFile.cpp
    KeptFile.h
    OneCopy.cpp
    OneCopy.h
    SessionClientService.cpp
    DeviceIdentity.cpp
    SessionClientService.h
    RulesetService.cpp
    RulesetService.h
    FormulaCheck.cpp
    FormulaCheck.h
    SheetPdf.cpp
    SheetPdf.h
    PackDownloader.cpp
    PackDownloader.h
    SessionService.cpp
    SessionService.h
    WheelScroll.cpp
    WheelScroll.h
)

set(GRIMOIRE_UI_QML
    qml/Main.qml
    qml/AboutPage.qml
    qml/AbilityModesEditor.qml
    qml/AddCustomFeatureDialog.qml
    qml/ChangeRulesetDialog.qml
    qml/CharacterInfoDialog.qml
    qml/ItemCustomizeDialog.qml
    qml/NameDialog.qml
    qml/PackDownloadDialog.qml
    qml/Theme.qml
    qml/GameVocab.qml
    qml/Card.qml
    qml/Label.qml
    qml/MenuAction.qml
    qml/PushButton.qml
    qml/NavRail.qml
    qml/CharacterSheet.qml
    qml/SheetHeader.qml
    qml/SheetNotices.qml
    qml/SheetLeftColumn.qml
    qml/SheetMiddleColumn.qml
    qml/SheetSideColumn.qml
    qml/DiagnosticsDialog.qml
    qml/ExportChoiceDialog.qml
    qml/GiftDialog.qml
    qml/HitDiceRecoveryDialog.qml
    qml/HitPointDialog.qml
    qml/LevelUpDialog.qml
    qml/ResourceAdjustDialog.qml
    qml/UseCardDialog.qml
    qml/CardRow.qml
    qml/SheetBag.qml
    qml/InfusionList.qml
    qml/InfusionText.qml
    qml/InfusionPickDialog.qml
    qml/InfuseItemDialog.qml
    qml/SettingsPage.qml
    qml/SheetExploration.qml
    qml/Tappable.qml
    qml/PictureField.qml
    qml/SheetStatus.qml
    qml/WeaponMasteryPanel.qml
    qml/SheetSkills.qml
    qml/SheetNotes.qml
    qml/HomePage.qml
    qml/Avatar.qml
    qml/EffectCard.qml
    qml/ChoicePanel.qml
    qml/ChoiceDialog.qml
    qml/AuditDialog.qml
    qml/AskDialog.qml
    qml/HistoryDialog.qml
    qml/PrepareFightDialog.qml
    qml/MonsterEditions.qml
    qml/PreviewDialog.qml
    qml/ProgressionPlannerDialog.qml
    qml/ReplaceSpellDialog.qml
    qml/PrepareSpellsDialog.qml
    qml/SpellFilterBar.qml
    qml/SpellFilterMemory.qml
    qml/SpellDetailDrawer.qml
    qml/HitPointRecalcDialog.qml
    qml/ReplacePoolOptionDialog.qml
    qml/ChangeBackgroundDialog.qml
    qml/AncestryPicks.qml
    qml/SpeciesPicksDialog.qml
    qml/PackageBuilderDialog.qml
    qml/InstalledPackagesDialog.qml
    qml/VersionHistoryDialog.qml
    qml/WelcomeDialog.qml
    qml/WorkPopup.qml
    qml/FreeEditDialog.qml
    qml/RuleProfileDialog.qml
    qml/CreationDetailDialog.qml
    qml/CharactersPage.qml
    qml/BuilderPage.qml
    qml/BuilderFlow.qml
    qml/BuilderStepRail.qml
    qml/BuilderBasicsStep.qml
    qml/BuilderHouseRules.qml
    qml/BuilderSpeciesStep.qml
    qml/BuilderClassStep.qml
    qml/BuilderSubclassStep.qml
    qml/BuilderLevelsStep.qml
    qml/BuilderBackgroundStep.qml
    qml/BuilderScoresStep.qml
    qml/BuilderChoicesStep.qml
    qml/BuilderChosenSpells.qml
    qml/BuilderSummary.qml
    qml/ChoiceCard.qml
    qml/SourceLine.qml
    qml/ListBar.qml
    qml/ChoiceCards.qml
    qml/NewHomebrewButtons.qml
    qml/AbilityPicks.qml
    qml/LongList.qml
    qml/LongListMore.qml
    qml/LongListSearch.qml
    qml/FilterPanel.qml
    qml/FilterRow.qml
    qml/ActiveFilters.qml
    qml/ExtraItemDialog.qml
    qml/CustomItemDialog.qml
    qml/ExtraSpellDialog.qml
    qml/ExtraSkillDialog.qml
    qml/ExtraLanguageDialog.qml
    qml/ExtraToolDialog.qml
    qml/DeleteCharacterDialog.qml
    qml/HomebrewPage.qml
    qml/HomebrewHub.qml
    qml/HomebrewImportReview.qml
    qml/HomebrewBuilder.qml
    qml/HomebrewBasicsSection.qml
    qml/HomebrewFeatSection.qml
    qml/HomebrewFeatureSection.qml
    qml/HomebrewSpellSection.qml
    qml/HomebrewItemSection.qml
    qml/HomebrewClassSection.qml
    qml/HomebrewSubclassSection.qml
    qml/HomebrewRaceSection.qml
    qml/HomebrewSubraceSection.qml
    qml/HomebrewMonsterSection.qml
    qml/HomebrewSpellListSection.qml
    qml/HomebrewConditionSection.qml
    qml/HomebrewOptionSection.qml
    qml/HomebrewBackgroundSection.qml
    qml/HomebrewLivePreview.qml
    qml/DraftPicture.qml
    qml/DeleteHomebrewDialog.qml
    qml/LibraryPage.qml
    qml/LivePlayPage.qml
    qml/LivePlayCombatantDetail.qml
    qml/LivePlayRoomHosting.qml
    qml/LivePlayRoomJoining.qml
    qml/AddCombatantsDialog.qml
    qml/SecretRollDialog.qml
    qml/CampaignsPage.qml
    qml/CampaignPagesView.qml
    qml/CampaignBoard.qml
    qml/BoardWindow.qml
    qml/ImportPagesDialog.qml
    qml/ImportMonstersDialog.qml
    qml/LinkText.qml
    qml/PageLinks.qml
    qml/TableControls.qml
    qml/TableScreen.qml
    qml/RoomTools.qml
    qml/RecordDetail.qml
    qml/CommandPalette.qml
    qml/TraitEditor.qml
    qml/LevelFeatures.qml
    qml/TraitAdvanced.qml
    qml/Toggle.qml
    qml/HitDie.qml
    qml/SectionTitle.qml
    qml/ChoiceList.qml
    qml/Chips.qml
    qml/DialogBody.qml
    qml/FieldText.qml
    qml/FieldInput.qml
    qml/FieldArea.qml
    qml/SchemaFieldEditor.qml
    qml/SchemaForm.qml
    qml/GenericRecordEditor.qml
    qml/CampaignMembershipDialog.qml
    qml/CategoryDialog.qml
)

set(GRIMOIRE_UI_RESOURCES
    fonts/GrimoireText-Regular.ttf
    fonts/GrimoireText-Medium.ttf
    fonts/GrimoireText-SemiBold.ttf
    fonts/GrimoireText-Bold.ttf
    fonts/GrimoireDisplay-SemiBold.ttf
    js/monsterReader.js
)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/GameVocab.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/SpellFilterMemory.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# The view models, the services and the QML, as the QML module "Grimoire" in a static library. The application and the two test programs link
# it, so every one of them runs the same code and none keeps a source list of its own.
qt_add_library(grimoire_ui_lib STATIC ${GRIMOIRE_UI_SOURCES})
qt_add_qml_module(grimoire_ui_lib
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/module/Grimoire   # not beside the program: its folder is an import path, and the module is linked in
    URI Grimoire
    VERSION 1.0
    QML_FILES ${GRIMOIRE_UI_QML}
    RESOURCES ${GRIMOIRE_UI_RESOURCES}
)
target_include_directories(grimoire_ui_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(grimoire_ui_lib PRIVATE GRIMOIRE_VERSION="${PROJECT_VERSION}")   # the version the About page shows
# The GRIMOIRE_DEBUG_* environment switches (see AppContext.h) are compiled in only on request, never into the program people get.
option(GRIMOIRE_DEBUG_HOOKS "Read the GRIMOIRE_DEBUG_* screenshot switches from the environment" OFF)
if(GRIMOIRE_DEBUG_HOOKS)
    target_compile_definitions(grimoire_ui_lib PUBLIC GRIMOIRE_DEBUG_HOOKS)   # public: a test of the switch being off is left out of such a build
endif()
target_link_libraries(grimoire_ui_lib PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Network grimoire_core)

qt_add_executable(grimoire_ui main.cpp)
# a test version given to someone takes another name ("Grimoire test"), so it never opens what the released program keeps
set(GRIMOIRE_DATA_NAME "Grimoire" CACHE STRING "The name the program keeps its data and settings under")
target_compile_definitions(grimoire_ui PRIVATE GRIMOIRE_DATA_NAME="${GRIMOIRE_DATA_NAME}")
target_link_libraries(grimoire_ui PRIVATE grimoire_ui_lib grimoire_ui_libplugin)
set_target_properties(grimoire_ui PROPERTIES WIN32_EXECUTABLE ON)
if(WIN32)
    # the red book icon (the Linux package has it in ui/linux) and the name and version Windows shows
    configure_file(windows/grimoire.rc.in grimoire.rc @ONLY)
    target_sources(grimoire_ui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/grimoire.rc)
endif()
if(APPLE)
    # a Mac app, Grimoire.app: its icon, and its description (ui/macos/Info.plist.in) with the name and version
    set_source_files_properties(macos/grimoire.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(grimoire_ui PRIVATE macos/grimoire.icns)
    set_target_properties(grimoire_ui PROPERTIES
        MACOSX_BUNDLE ON
        OUTPUT_NAME Grimoire
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.nkvanch.grimoire
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
endif()

# the content packs that ship beside the program. One target copies them: grimoire_ui and grimoire_ui_tests are built into the same
# folder, and a copy step on each ran at the same time and collided ("Error copying directory", 2026-11-25).
# A generator with a folder per configuration (Visual Studio) builds the programs into <build>/<config>; ninja and make into <build>. Not
# $<TARGET_FILE_DIR:grimoire_ui>: naming the program here would make this target depend on it, and it depends on this one.
get_property(GRIMOIRE_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(GRIMOIRE_MULTI_CONFIG)
    set(GRIMOIRE_UI_PACKS_DIR ${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/packs)
else()
    set(GRIMOIRE_UI_PACKS_DIR ${CMAKE_CURRENT_BINARY_DIR}/packs)
endif()
add_custom_target(grimoire_ui_packs
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/content/packs ${GRIMOIRE_UI_PACKS_DIR})
add_dependencies(grimoire_ui grimoire_ui_packs)


# The view model's review flow without the window (the decisions are tested in core; this checks the window's calls through to them).
qt_add_executable(grimoire_ui_tests
    tests/ui_tests_main.cpp
    tests/test_builder_edits_vm.cpp
    tests/test_monster_import_vm.cpp
    tests/test_import_review_vm.cpp
    tests/test_character_vm.cpp
    tests/test_item_customize_vm.cpp
    tests/test_pack_download_vm.cpp
    tests/test_library_vm.cpp
    tests/test_monster_editions_vm.cpp
    tests/test_session_client_vm.cpp
    tests/test_session_prep_vm.cpp
    tests/test_interop_phone_vm.cpp
    tests/test_generic_app_vm.cpp
    tests/test_pictures_vm.cpp
    tests/test_campaign_pages_vm.cpp
)
target_link_libraries(grimoire_ui_tests PRIVATE grimoire_ui_lib Catch2::Catch2 sqlite3)   # to make a database refuse a write
target_compile_definitions(grimoire_ui_tests PRIVATE GRIMOIRE_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_dependencies(grimoire_ui_tests grimoire_ui_packs)

# The application tests: the real window (Main.qml and every component under it) is started in an offscreen platform and driven the way a
# person drives it, by clicking and typing into what it draws. The same QML module and view models as the application itself.
qt_add_executable(grimoire_ui_app_tests
    tests/app_tests_main.cpp
    tests/test_generic_form_ui.cpp
    tests/BrowserStandIn.h
    tests/test_choice_dialog_ui.cpp
    tests/test_builder_point_buy_ui.cpp
    tests/test_builder_subclass_ui.cpp
    tests/test_builder_campaign_ui.cpp
    tests/test_builder_roll_ui.cpp
    tests/test_builder_inline_choices_ui.cpp
    tests/test_builder_equipment_extras_ui.cpp
    tests/test_hit_point_notice_ui.cpp
    tests/test_background_misses_ui.cpp
    tests/test_species_picks_ui.cpp
    tests/test_prepare_spells_ui.cpp
    tests/test_multiclass_overrule_ui.cpp
    tests/test_session_host_ui.cpp
    tests/test_builder_levels_ui.cpp
    tests/test_builder_picks_ui.cpp
    tests/test_spell_pick_builder_ui.cpp
    tests/test_sheet_layout_ui.cpp
    tests/test_about_ui.cpp
    tests/test_level_planner_ui.cpp
    tests/test_active_campaign_ui.cpp
    tests/test_campaign_pages_ui.cpp
    tests/test_monster_import_ui.cpp
    tests/test_exploration_ui.cpp
    tests/test_welcome_ui.cpp
    tests/test_settings_ui.cpp
    tests/test_prepared_fight_ui.cpp
    tests/test_accessibility_ui.cpp
    tests/test_pictures_ui.cpp
    tests/test_formulas_ui.cpp
    tests/test_choice_chains_ui.cpp
    tests/test_marks_ui.cpp
    tests/test_allocation_ui.cpp
    tests/test_levelup_refusal_ui.cpp
    tests/test_gifts_ui.cpp
    tests/test_record_overlay_ui.cpp
    tests/test_summons_ui.cpp
    tests/test_heroic_inspiration_ui.cpp
    tests/test_item_customize_ui.cpp
    tests/test_infusions_ui.cpp
    tests/test_diagnostics_ui.cpp
    tests/test_sheet_pdf_ui.cpp
    tests/test_dm_ruling_ui.cpp
    tests/test_waves_recharge_ui.cpp
    tests/test_pack_download_ui.cpp
    tests/test_library_app_ui.cpp
    tests/test_long_lists_ui.cpp
    tests/test_characters_list_ui.cpp
    tests/test_pack_management_app_ui.cpp
    tests/test_wheel_scroll_ui.cpp
    tests/test_builder_edits_ui.cpp
    tests/test_builder_filters_ui.cpp
    tests/test_builder_import_ui.cpp
    tests/test_spell_slots_ui.cpp
    tests/test_builder_origin_ui.cpp
    tests/test_unsaved_close_ui.cpp
    tests/test_remove_spell_ui.cpp
    tests/test_modes_ui.cpp
    tests/test_trait_editor_speed_ui.cpp
    tests/test_hidden_failures_ui.cpp
    tests/test_one_copy_ui.cpp
    tests/test_about_text_ui.cpp
    tests/test_whole_controls_ui.cpp
)
# its own folder: the application's folder holds a deployed copy of Qt with only the Windows platform plugin, and these tests need the offscreen one
set_target_properties(grimoire_ui_app_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/app_tests)
target_include_directories(grimoire_ui_app_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
target_compile_definitions(grimoire_ui_app_tests PRIVATE GRIMOIRE_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures" GRIMOIRE_VERSION="${PROJECT_VERSION}")
target_link_libraries(grimoire_ui_app_tests PRIVATE grimoire_ui_lib grimoire_ui_libplugin Qt6::Test Catch2::Catch2)
add_custom_command(TARGET grimoire_ui_app_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/content/packs $<TARGET_FILE_DIR:grimoire_ui_app_tests>/packs)

# Both suites under ctest: no screen, and Qt's own bin folder on the PATH (the programs are not deployed with Qt beside them).
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
    get_target_property(GRIMOIRE_QMAKE Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(GRIMOIRE_QT_BIN "${GRIMOIRE_QMAKE}" DIRECTORY)
    foreach(suite grimoire_ui_tests grimoire_ui_app_tests)
        add_test(NAME ${suite} COMMAND ${suite} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
        set_tests_properties(${suite} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${GRIMOIRE_QT_BIN}"
            TIMEOUT 1800)
    endforeach()
else()
    message(STATUS "CMake older than 3.22: the UI suites are not registered with ctest; run them through tools/check_all.ps1")
endif()
