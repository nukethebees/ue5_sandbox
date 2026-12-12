#include "SpaceGamePresentation/entities/EntityTypeDisplayNames.h"

namespace ioj::entity_type_display_names::Private {
auto get_entity_name(sim::EntityType const type,
                     TCHAR const* const player_ship,
                     TCHAR const* const turret,
                     TCHAR const* const capital_ship,
                     TCHAR const* const capital_ship_fighter) -> FString const& {
    switch (type) {
        case ::ioj::sim::EntityType::PlayerShip: {
            static FString const name{player_ship};
            return name;
        }
        case ::ioj::sim::EntityType::Turret: {
            static FString const name{turret};
            return name;
        }
        case ::ioj::sim::EntityType::CapitalShip: {
            static FString const name{capital_ship};
            return name;
        }
        case ::ioj::sim::EntityType::Mine: {
            static FString const name{TEXT("Mine")};
            return name;
        }
        case ::ioj::sim::EntityType::Fighter: {
            static FString const name{capital_ship_fighter};
            return name;
        }
        default: {
            static FString const name{TEXT("Unhandled")};
            return name;
        }
    }
}
}

namespace ioj {
auto get_entity_display_name(sim::EntityType const type) -> FString const& {
    return entity_type_display_names::Private::get_entity_name(type,
                                                               TEXT("Player Ship"),
                                                               TEXT("Turret"),
                                                               TEXT("Capital Ship"),
                                                               TEXT("Capital Ship Fighter"));
}

auto get_entity_class_name(sim::EntityType const type) -> FString const& {
    return entity_type_display_names::Private::get_entity_name(
        type, TEXT("PlayerShip"), TEXT("Turret"), TEXT("CapitalShip"), TEXT("Fighter"));
}

auto get_entity_short_name(sim::EntityType const type) -> FString const& {
    return entity_type_display_names::Private::get_entity_name(
        type, TEXT("Player"), TEXT("Turret"), TEXT("Capital"), TEXT("Fighter"));
}
}
