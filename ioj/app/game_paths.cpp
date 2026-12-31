#include "app/game_paths.h"

#include <string_view>

namespace ioj {
inline constexpr std::string_view game_dir{R"(%LOCALAPPDATA%\NukeTheBees\ioj\)"};

void GamePaths::setup(Strings& strings, ApplicationErrors& errors) noexcept {}
}
