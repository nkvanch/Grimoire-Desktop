cmake_minimum_required(VERSION 3.20)
project(grimoire VERSION 0.1.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.5.4
)
FetchContent_MakeAvailable(catch2)
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)

# JSON for packs and characters.
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
)
FetchContent_MakeAvailable(nlohmann_json)

# tl::expected (CC0, single header): the Result<T> of the schema/validation code. C++20 has no std::expected.
set(EXPECTED_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(EXPECTED_BUILD_PACKAGE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    expected
    GIT_REPOSITORY https://github.com/TartanLlama/expected.git
    GIT_TAG v1.1.0
)
FetchContent_MakeAvailable(expected)

# Ed25519 (with the SHA-512 variant the TypeScript app's @noble/curves uses) for pack signatures.
FetchContent_Declare(
    monocypher
    GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git
    GIT_TAG 4.0.2
)
FetchContent_MakeAvailable(monocypher)
add_library(monocypher STATIC
    ${monocypher_SOURCE_DIR}/src/monocypher.c
    ${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c
)
target_include_directories(monocypher PUBLIC ${monocypher_SOURCE_DIR}/src ${monocypher_SOURCE_DIR}/src/optional)

# SQLite (amalgamation) for the local character store.
FetchContent_Declare(
    sqlite_amalgamation
    URL https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip
    URL_HASH SHA256=77823cb110929c2bcb0f5d48e4833b5c59a8a6e40cdea3936b99e199dbbe5784
)
FetchContent_MakeAvailable(sqlite_amalgamation)
add_library(sqlite3 STATIC ${sqlite_amalgamation_SOURCE_DIR}/sqlite3.c)
target_include_directories(sqlite3 PUBLIC ${sqlite_amalgamation_SOURCE_DIR})

# Our own code (everything added below) is compiled with the compiler's fuller set of warnings. The libraries above are not ours to
# warn about: their own sources keep the default level, and their headers are marked as system headers so they stay quiet in our files.
foreach(dependency nlohmann_json expected Catch2 Catch2WithMain)
    if(TARGET ${dependency})
        get_target_property(dependency_includes ${dependency} INTERFACE_INCLUDE_DIRECTORIES)
        if(dependency_includes)
            set_target_properties(${dependency} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${dependency_includes}")
        endif()
    endif()
endforeach()
if(MSVC)
    # Not the four "declaration hides a previous one" warnings: a name reused in an inner block is common in the long rule functions, and
    # GCC and Clang do not count it under -Wall -Wextra either.
    add_compile_options(/W4 /WX)   # /WX: a warning stops the build (docs/CODING_RULES.md, C-01)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)   # std::getenv and its like are standard C++; the replacements MSVC suggests are not
else()
    # not missing-field-initializers: a struct written with only the members that differ from their defaults is the house style
    add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
endif()

# A build for a test run only: the JSON library's unchecked misuse throws, so a test names it (core/io/JsonChecks.h)
option(GRIMOIRE_JSON_CHECKS "Make the JSON library's unchecked misuse throw, for a test run" OFF)
if(GRIMOIRE_JSON_CHECKS)
    if(MSVC)
        # /Z7 and /DEBUG: debug information, so a failed check names the calls that led to it
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/FI${CMAKE_SOURCE_DIR}/core/io/JsonChecks.h>" /Z7)
        add_link_options(/DEBUG)
    else()
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-include>" "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_SOURCE_DIR}/core/io/JsonChecks.h>")
    endif()
endif()

enable_testing()

add_subdirectory(core)
add_subdirectory(tests)

# The architecture checks (docs/architecture/ARCHITECTURE_CONSTITUTION_v1.0.md): forbidden include directions, game-specific words in the
# universal kernel, Qt in core, and gameplay formulas re-implemented in QML. The first fails on new violations; the second tests the checker.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME architecture_check COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/architecture/check.py)
    add_test(NAME architecture_check_tests COMMAND ${Python3_EXECUTABLE} -m unittest discover -s ${CMAKE_SOURCE_DIR}/tools/architecture)
endif()

option(GRIMOIRE_BUILD_UI "Build the Qt desktop window (needs Qt 6)" OFF)
if(GRIMOIRE_BUILD_UI)
    add_subdirectory(ui)
endif()
