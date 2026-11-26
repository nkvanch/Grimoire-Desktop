# The early typed-entity prototype (ADR-003, see README.md): kept, isolated, linked by nothing but its demo and its two tests.
add_library(grimoire_prototype STATIC
    Abilities.cpp
    ContentRegistry.cpp
    DerivedStats.cpp
    EffectResolver.cpp
    Entity.cpp
    ProofSliceContent.cpp
)
target_link_libraries(grimoire_prototype PUBLIC grimoire_dnd5e)

add_executable(grimoire_prototype_demo demo.cpp)
target_link_libraries(grimoire_prototype_demo PRIVATE grimoire_prototype)
