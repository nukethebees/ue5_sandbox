#pragma once

#include <ioj/enum_traits.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_command_bits.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/physical_key.h>

#include <cassert>
#include <cstdint>
#include <utility>

namespace ioj {
struct MenuButton {
    MenuCommand command;
    bool repeat;
};

class InputCommand {
  public:
    constexpr explicit InputCommand(host::PlayerAction action)
        : bits_{InputCommandKind::Action, std::to_underlying(action), false} {}
    constexpr explicit InputCommand(MenuButton button)
        : bits_{InputCommandKind::Navigation, std::to_underlying(button.command), button.repeat} {}
    constexpr explicit InputCommand(PhysicalKey key)
        : bits_{InputCommandKind::Capture, std::to_underlying(key), false} {}

    constexpr auto kind() const -> InputCommandKind { return bits_.kind(); }
    constexpr auto action() const -> host::PlayerAction {
        assert(kind() == InputCommandKind::Action);
        return static_cast<host::PlayerAction>(bits_.payload());
    }
    constexpr auto button() const -> MenuButton {
        assert(kind() == InputCommandKind::Navigation);
        return {static_cast<MenuCommand>(bits_.payload()), bits_.repeat()};
    }
    constexpr auto key() const -> PhysicalKey {
        assert(kind() == InputCommandKind::Capture);
        return static_cast<PhysicalKey>(bits_.payload());
    }

  private:
    InputCommandBits bits_;
};

static_assert(sizeof(InputCommand) == sizeof(std::uint16_t));
static_assert(InputCommandBits::is_valid_payload(std::to_underlying(enum_range<PhysicalKey>.max)));
static_assert(InputCommandBits::is_valid_payload(std::to_underlying(enum_range<MenuCommand>.max)));
static_assert(
    InputCommandBits::is_valid_payload(std::to_underlying(enum_range<host::PlayerAction>.max)));
}
