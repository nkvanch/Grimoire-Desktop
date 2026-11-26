#pragma once

#include "core/state/IdSource.h"
#include "ui/ContentService.h"
#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

// Helpers both the window tests and the view-model tests use. AppHarness.h, which includes this, needs QtTest, which the view-model suite
// does not link.
namespace apptest {

// the ids a test makes when it does not care which: one counting source shared by the test program, so a test's ids depend on what ran
// before it; a test that checks an id makes its own CountingIds
inline grimoire::IdSource& ids() {
    static grimoire::CountingIds source;
    return source;
}

// the app's own homebrew library (a throwaway one in tests)
inline grimoire::HomebrewStore& library() {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    return *store;
}

} // namespace apptest
