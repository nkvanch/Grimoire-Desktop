#pragma once

#include <string>

namespace grimoire {

// A nominal-typed string id: TypedId<FeatureIdTag> and TypedId<ResourceIdTag>
// are distinct types even though both just wrap a std::string, so passing a
// FeatureId where a ResourceId is expected is a compile error.
template <typename Tag> struct TypedId {
    std::string value;

    bool operator==(const TypedId&) const = default;
};

struct EntityIdTag {};
struct FeatureIdTag {};
struct ResourceIdTag {};
struct AbilityIdTag {};

using EntityId = TypedId<EntityIdTag>;
using FeatureId = TypedId<FeatureIdTag>;
using ResourceId = TypedId<ResourceIdTag>;
using AbilityId = TypedId<AbilityIdTag>;

} // namespace grimoire

// Hash support so TypedId<T> can key std::unordered_map.
namespace std {
template <typename Tag> struct hash<grimoire::TypedId<Tag>> {
    size_t operator()(const grimoire::TypedId<Tag>& id) const noexcept { return std::hash<std::string>{}(id.value); }
};
} // namespace std
