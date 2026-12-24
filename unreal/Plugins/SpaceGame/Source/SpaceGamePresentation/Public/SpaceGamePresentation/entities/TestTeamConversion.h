#pragma once

#include "ioj/levels/team.h"
#include "SpaceGamePresentation/entities/TestTeam.h"
namespace ioj {
[[nodiscard]] constexpr auto to_native(ETestTeam const value) noexcept -> ::ioj::Team {
    switch (value) {
        case ETestTeam::White: {
            return ::ioj::Team::White;
        }
        case ETestTeam::Red: {
            return ::ioj::Team::Red;
        }
        case ETestTeam::Green: {
            return ::ioj::Team::Green;
        }
        case ETestTeam::Blue: {
            return ::ioj::Team::Blue;
        }
        case ETestTeam::Magenta: {
            return ::ioj::Team::Magenta;
        }
        case ETestTeam::Yellow: {
            return ::ioj::Team::Yellow;
        }
    }

    return static_cast<::ioj::Team>(value);
}

[[nodiscard]] constexpr auto to_unreal(::ioj::Team const value) noexcept -> ETestTeam {
    switch (value) {
        case ::ioj::Team::White: {
            return ETestTeam::White;
        }
        case ::ioj::Team::Red: {
            return ETestTeam::Red;
        }
        case ::ioj::Team::Green: {
            return ETestTeam::Green;
        }
        case ::ioj::Team::Blue: {
            return ETestTeam::Blue;
        }
        case ::ioj::Team::Magenta: {
            return ETestTeam::Magenta;
        }
        case ::ioj::Team::Yellow: {
            return ETestTeam::Yellow;
        }
    }

    return static_cast<ETestTeam>(value);
}

} // namespace ioj
