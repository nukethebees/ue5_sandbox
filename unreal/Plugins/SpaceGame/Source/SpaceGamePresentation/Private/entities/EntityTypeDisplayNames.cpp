#include "SpaceGamePresentation/entities/EntityTypeDisplayNames.h"

namespace ioj::entity_type_display_names::Private {
auto get_entity_name(sim::EntityType const type,
                     TCHAR const* const player_ship,
                     TCHAR const* const turret,
                     TCHAR const* const capital_ship,
                     TCHAR const* const capital_ship_fighter,
                     TCHAR const* const tube_spinner,
                     TCHAR const* const repair_craft) -> FString const& {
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
        case ::ioj::sim::EntityType::Fighter: {
            static FString const name{capital_ship_fighter};
            return name;
        }
        case ::ioj::sim::EntityType::TubeSpinner: {
            static FString const name{tube_spinner};
            return name;
        }
        case ::ioj::sim::EntityType::RepairCraft: {
            static FString const name{repair_craft};
            return name;
        }
        case sim::EntityType::Mine: {
            static FString const name{TEXT("Mine")};
            return name;
        }
        case sim::EntityType::Asteroid: {
            static FString const name{TEXT("Asteroid")};
            return name;
        }
        case sim::EntityType::ResourceDeposit: {
            static FString const name{TEXT("Resource Deposit")};
            return name;
        }
        case sim::EntityType::PowerNode: {
            static FString const name{TEXT("Power Node")};
            return name;
        }
        case sim::EntityType::PointsFactory: {
            static FString const name{TEXT("Points Factory")};
            return name;
        }
        case sim::EntityType::ResourceBuilding: {
            static FString const name{TEXT("Resource Building")};
            return name;
        }
        case sim::EntityType::Transport: {
            static FString const name{TEXT("Transport")};
            return name;
        }
        case sim::EntityType::MissilePlatform: {
            static FString const name{TEXT("Missile Platform")};
            return name;
        }
        case sim::EntityType::Missile: {
            static FString const name{TEXT("Missile")};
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
                                                               TEXT("Capital Ship Fighter"),
                                                               TEXT("Tube Spinner"),
                                                               TEXT("Repair Craft"));
}

auto get_entity_class_name(sim::EntityType const type) -> FString const& {
    return entity_type_display_names::Private::get_entity_name(type,
                                                               TEXT("PlayerShip"),
                                                               TEXT("Turret"),
                                                               TEXT("CapitalShip"),
                                                               TEXT("Fighter"),
                                                               TEXT("TubeSpinner"),
                                                               TEXT("RepairCraft"));
}

auto get_entity_short_name(sim::EntityType const type) -> FString const& {
    return entity_type_display_names::Private::get_entity_name(type,
                                                               TEXT("Player"),
                                                               TEXT("Turret"),
                                                               TEXT("Capital"),
                                                               TEXT("Fighter"),
                                                               TEXT("Spinner"),
                                                               TEXT("Repair"));
}
}
