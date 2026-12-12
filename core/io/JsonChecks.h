// Put in front of every C++ file of a GRIMOIRE_JSON_CHECKS build (CMakeLists.txt), never of a build to hand to people.
// The JSON library checks some misuse only with JSON_ASSERT, which a Release build compiles to nothing: a `const` operator[] read of a key
// that is not there then reads past the end of the object. Here a failed check throws, with the calls that led to it, so the test that
// reached it fails and says where. Inside a noexcept function of the library it ends the program instead, no worse than reading past the end.
#pragma once

namespace grimoire {
[[noreturn]] void jsonCheckFailed(const char* check);   // core/io/JsonChecks.cpp, built only with the option
}

#define JSON_ASSERT(x) ((x) ? static_cast<void>(0) : ::grimoire::jsonCheckFailed(#x))
