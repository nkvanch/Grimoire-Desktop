#pragma once
// A name made into an id, the one rule for it in the engine and the phone app's (traitCompiler.ts toId):
// lower case, every run of other characters one underscore, none at either end. "Melf's Acid Arrow" -> "melf_s_acid_arrow".
#include <cctype>
#include <string>

namespace grimoire {

inline std::string toId(const std::string& name) {
    std::string out;
    for (char c : name) {
        const char l = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if ((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9')) out.push_back(l);
        else if (!out.empty() && out.back() != '_') out.push_back('_');
    }
    if (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

} // namespace grimoire
