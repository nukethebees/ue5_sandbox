#pragma once

#include <ioj/team_array.h>
#include <ioj/team_relation.h>

namespace ioj {
class TeamRelationships {
  public:
    constexpr TeamRelationships() {
        for (auto team : EnumTraits<Team>::values) {
            relations_[team][team] = TeamRelation::Friendly;
        }
    }

    constexpr auto relation(Team first, Team second) const -> TeamRelation {
        return relations_[first][second];
    }

    constexpr auto hostile(Team first, Team second) const -> bool {
        return relation(first, second) == TeamRelation::Hostile;
    }

    constexpr void set(Team first, Team second, TeamRelation relation) {
        relations_[first][second] = relation;
        relations_[second][first] = relation;
    }

  private:
    TeamArray<TeamArray<TeamRelation>> relations_{};
};
}
