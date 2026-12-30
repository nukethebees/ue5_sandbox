#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/profiles/sample_profile_records.h>
#include <ioj/profiles/score_record.h>
#include <ioj/profiles/timestamp.h>

#include <chrono>

namespace ioj {
auto current_timestamp() -> Timestamp {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
auto sample_profile_records() -> std::array<ScoreRecord, 4> {
    using namespace std::chrono;
    auto const date = [](int y, unsigned m, unsigned d, int hour, int minute) {
        return duration_cast<seconds>(sys_days{year{y} / m / d}.time_since_epoch() + hours{hour} +
                                      minutes{minute})
            .count();
    };
    return {{{.date = date(2026, 8, 20, 19, 5),
              .level_name = NonEmptyString::make("VegaPatrol"),
              .outcome = LevelOutcome::Victory,
              .kills = 18,
              .time_seconds = NonNegativeFinite<float>{3180.f}},
             {.date = date(2026, 8, 24, 21, 15),
              .level_name = NonEmptyString::make("ConvoyEscort"),
              .outcome = LevelOutcome::Victory,
              .kills = 24,
              .time_seconds = NonNegativeFinite<float>{4946.f}},
             {.date = date(2026, 8, 25, 9, 5),
              .level_name = NonEmptyString::make("FleetInterception"),
              .outcome = LevelOutcome::Defeat,
              .kills = 7,
              .time_seconds = NonNegativeFinite<float>{972.f}},
             {.date = date(2026, 8, 27, 20, 30),
              .level_name = NonEmptyString::make("VegaDefence"),
              .outcome = LevelOutcome::Victory,
              .kills = 22,
              .time_seconds = NonNegativeFinite<float>{4354.f}}}};
}
}
