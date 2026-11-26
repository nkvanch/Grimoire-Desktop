#pragma once

#include <tl/expected.hpp>

#include <string>
#include <utility>
#include <vector>

namespace grimoire {

// Result<T> is tl::expected because C++20 has no std::expected. Swap the alias when the project moves to C++23.
enum class ErrorCode {
    InvalidSchema,
    MissingReference,
    VersionConflict,
    PermissionDenied,
    RequirementFailed,
    InvalidOperation,
    StateConflict,
    UnsupportedCapability,
    PersistenceFailure,
};

struct Error {
    ErrorCode code;
    std::string message;
    std::string path;
};

template <typename T> using Result = tl::expected<T, Error>;

inline tl::unexpected<Error> fail(ErrorCode code, std::string message, std::string path = std::string()) {
    return tl::unexpected<Error>(Error{code, std::move(message), std::move(path)});
}

// How bad a problem is. Whether a mechanic can be automated is a separate question (MechanicSupport) and is never a severity.
enum class Severity {
    Info,
    Warning,
    Error,
};

// Which stage of checking found it: the schema's own declaration, the shape of the data, references between definitions,
// meaning that needs more than one field, whether the engine knows the mechanic, and whether it can be applied to this game.
enum class ValidationCategory {
    Schema,
    Structure,
    Reference,
    Semantic,
    Mechanic,
    Application,
};

struct ValidationIssue {
    Severity severity;
    ValidationCategory category;
    ErrorCode code;
    std::string message;
    std::string path;   // where in the definition: "senses[1].range"
};

using ValidationReport = std::vector<ValidationIssue>;

inline ValidationIssue makeIssue(Severity severity, ValidationCategory category, ErrorCode code, std::string message, std::string path = std::string()) {
    return ValidationIssue{severity, category, code, std::move(message), std::move(path)};
}

inline bool hasErrors(const ValidationReport& report) {
    for (const auto& issue : report)
        if (issue.severity == Severity::Error) return true;
    return false;
}

// "senses" + "[1].range" -> "senses[1].range"; "a" + "b" -> "a.b"; either side may be empty.
inline std::string joinPath(const std::string& parent, const std::string& child) {
    if (parent.empty()) return child;
    if (child.empty()) return parent;
    return child.front() == '[' ? parent + child : parent + "." + child;
}

// Appends `child` issues to `into`, with their paths placed under `parent`.
inline void appendUnder(ValidationReport& into, ValidationReport child, const std::string& parent) {
    for (auto& issue : child) {
        issue.path = joinPath(parent, issue.path);
        into.push_back(std::move(issue));
    }
}

} // namespace grimoire
