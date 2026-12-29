#include "app/input/input_system.h"
#include "app/input/physical/physical_input_system.h"
#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_command.h>
#include <ioj/menu/main_menu.h>
#include <ioj/settings/application_settings.h>
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings_view.h>
#include <ioj/testing/flight_bindings.h>

#include <gtest/gtest.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_joystick.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ioj::host::tests {
static_assert(InputCommand::storage.encoded_bits == 12);
static_assert(sizeof(InputCommand) == sizeof(std::uint16_t));
static_assert(sizeof(Modifiers) == 2);
static_assert(sizeof(PhysicalKey) == sizeof(std::uint16_t));
static_assert(std::to_underlying(PhysicalKey::A) == SDL_SCANCODE_A);
static_assert(std::to_underlying(PhysicalKey::RightAlt) == SDL_SCANCODE_RALT);
static_assert(!is_keyboard_key(static_cast<PhysicalKey>(SDL_SCANCODE_F24)));
static_assert(!is_keyboard_key(PhysicalKey::LeftMouseButton));
static_assert(!is_keyboard_key(PhysicalKey::GamepadLeftX));
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-optional-member"
#endif
struct Presentation {
    InputRoute route;
    MenuInputMode mode{};
    std::vector<MenuCommand> commands;
    std::vector<PhysicalKey> keys;
    std::optional<ObserverInput> motion;
    std::vector<PlayerAction> actions;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}

namespace ioj::tests {
class SdlPlayerInput : public ::testing::Test {
  protected:
    MainMenu menu_;
    host::tests::Presentation presentation_;
    void SetUp() override {
        SDL_SetMainReady();
        ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) << SDL_GetError();
        window_ = SDL_CreateWindow("Input test", 100, 100, 0);
        ASSERT_NE(window_, nullptr) << SDL_GetError();
        ASSERT_EQ(SDL_GetKeyboardFocus(), window_);
    }
    void TearDown() override {
        SDL_DestroyWindow(window_);
        SDL_Quit();
    }
    void frame(PhysicalInputSystem& devices, InputSystem& input) {
        auto& view{presentation_};
        input.poll(devices);
        auto const route{menu_.screen() == MenuScreen::Pause
                             ? InputRoute{InputContext::Menu, !menu_.navigation_blocked()}
                             : view.route};
        input.synchronize(devices, route, view.mode);
        input.map_pending_events(devices);
        for (auto const& command : input.commands()) {
            switch (command.kind()) {
                case InputCommandKind::ToggleFullscreen:
                    break;
                case InputCommandKind::Action: {
                    auto const action{command.action()};
                    view.actions.push_back(action);
                    if (action == host::PlayerAction::OpenPause) {
                        menu_.open(MenuScreen::Pause);
                    } else if (action == host::PlayerAction::RequestResume) {
                        menu_.open(MenuScreen::Closed);
                    }
                    break;
                }
                case InputCommandKind::Navigation: {
                    auto const navigation{command.navigation()};
                    if (menu_.screen() == MenuScreen::Pause) {
                        menu_.navigate_pause(navigation);
                    } else {
                        view.commands.push_back(navigation);
                    }
                    break;
                }
                case InputCommandKind::Capture:
                    view.keys.push_back(command.capture());
                    break;
            }
        }
        view.motion.reset();
        if (route.context == InputContext::Observer) {
            view.motion = input.observer_input();
        }
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-union"
#pragma clang diagnostic ignored "-Wioj-union-access"
#endif
    void key_event(SDL_Keycode key,
                   SDL_Scancode scancode,
                   SDL_Keymod modifiers = SDL_KMOD_NONE,
                   bool down = true) {
        SDL_Event event{};
        event.key.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = SDL_GetWindowID(window_);
        event.key.scancode = scancode;
        event.key.key = key;
        event.key.down = down;
        event.key.mod = modifiers;
        ASSERT_TRUE(SDL_PushEvent(&event));
    }
    auto push_button(Uint8 button, bool down) -> bool {
        SDL_Event event{};
        event.button.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.windowID = SDL_GetWindowID(window_);
        event.button.button = button;
        event.button.down = down;
        return SDL_PushEvent(&event);
    }
    auto push_focus(SDL_EventType kind) -> bool {
        SDL_Event event{};
        event.window.type = kind;
        event.window.windowID = SDL_GetWindowID(window_);
        return SDL_PushEvent(&event);
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    ControlsSettings settings_{};
    SDL_Window* window_{};
};

TEST_F(SdlPlayerInput, LevelAbortRequiresEndPressWithEitherShift) {
    PhysicalInputSystem devices{*window_};
    key_event(SDLK_END, SDL_SCANCODE_END);
    key_event(SDLK_END, SDL_SCANCODE_END, SDL_KMOD_LSHIFT, false);
    devices.poll();
    EXPECT_FALSE(level_abort_requested(devices));

    for (auto const shift : {SDL_KMOD_LSHIFT, SDL_KMOD_RSHIFT}) {
        key_event(SDLK_END, SDL_SCANCODE_END, shift);
        key_event(SDLK_END, SDL_SCANCODE_END, shift, false);
        devices.poll();
        EXPECT_TRUE(level_abort_requested(devices));

        devices.poll();
        EXPECT_FALSE(level_abort_requested(devices));
    }
}

TEST_F(SdlPlayerInput, AltEnterConsumesEnter) {
    constexpr std::array toggle{InputCommand::make_toggle_fullscreen()};
    ioj::testing::set_bindings(settings_.bindings,
                               {{FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::Enter}});
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_TRUE(std::ranges::equal(input.commands(), toggle));

    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_TRUE(std::ranges::equal(input.commands(),
                                   std::array{InputCommand::make_navigation(MenuCommand::Accept)}));

    presentation_.route = {InputContext::Gameplay};
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_RALT);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_TRUE(std::ranges::equal(input.commands(), toggle));
    EXPECT_TRUE(input.ship_input().events.empty());
}

TEST_F(SdlPlayerInput, RoutesQueuedInputAcrossMenuFlightAndObserver) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightAccelerateKeyboardMouse, PhysicalKey::W},
            {FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::LeftShift},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    auto& view{presentation_};
    EXPECT_EQ(devices.keyboard().label(PhysicalKey::W),
              SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_SCANCODE_W, SDL_KMOD_NONE, false)));
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    frame(devices, input);
    EXPECT_EQ(view.commands, std::vector{MenuCommand::Down});
    key_event(SDLK_TAB,
              SDL_SCANCODE_TAB,
              SDL_KMOD_RSHIFT | SDL_KMOD_LCTRL | SDL_KMOD_RALT | SDL_KMOD_LGUI | SDL_KMOD_CAPS);
    frame(devices, input);
    EXPECT_EQ(view.commands.back(), MenuCommand::Previous);
    key_event(SDLK_TAB, SDL_SCANCODE_TAB, SDL_KMOD_NONE, false);
    key_event(SDLK_TAB,
              SDL_SCANCODE_TAB,
              SDL_KMOD_LSHIFT | SDL_KMOD_RCTRL | SDL_KMOD_LALT | SDL_KMOD_RGUI);
    frame(devices, input);
    EXPECT_EQ(view.commands.back(), MenuCommand::Previous);

    view.route = {InputContext::Gameplay, false};
    key_event(SDLK_Z, SDL_SCANCODE_W);
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    frame(devices, input);
    EXPECT_EQ(input.ship_input().accelerator, 1.f);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostPressed);

    view.route = {InputContext::Observer};
    key_event(SDLK_D, SDL_SCANCODE_D);
    frame(devices, input);
    ASSERT_TRUE(view.motion);
    EXPECT_EQ(view.motion->right, 1.f);
    EXPECT_EQ(input.ship_input().accelerator, 0.f);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostReleased);

    key_event(SDLK_P, SDL_SCANCODE_P);
    key_event(SDLK_L, SDL_SCANCODE_L);
    frame(devices, input);
    auto const actions{std::vector{host::PlayerAction::ToggleSimulationPause,
                                   host::PlayerAction::ToggleCameraLock}};
    EXPECT_EQ(view.actions, actions);
    key_event(SDLK_P, SDL_SCANCODE_P, SDL_KMOD_NONE, false);
    key_event(SDLK_L, SDL_SCANCODE_L, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_EQ(view.actions, actions);
    EXPECT_TRUE(view.keys.empty());

    view.route = {InputContext::Menu};
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN, SDL_KMOD_NONE, false);
    view.mode = MenuInputMode::BindingCapture;
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    key_event(SDLK_A, SDL_SCANCODE_UNKNOWN);
    key_event(SDLK_RETURN, SDL_SCANCODE_KP_ENTER);
    frame(devices, input);
    EXPECT_EQ(view.keys, (std::vector<PhysicalKey>{PhysicalKey::Down, PhysicalKey::NumPadEnter}));
    EXPECT_EQ(view.commands.size(), 3u);
}

class LogicalPlayerInput : public SdlPlayerInput {
  protected:
    void map(PhysicalInputSystem& devices, InputSystem& input) {
        input.map_events(devices, batch_);
        batch_.clear();
    }
    PhysicalInputBatch batch_;
};

TEST_F(LogicalPlayerInput, NativeCursorReturnsOnMouseMotionFocusLossOrGamepadDisconnect) {
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    input.synchronize(devices, {InputContext::Menu}, {});
    EXPECT_TRUE(SDL_CursorVisible());

    auto const use_gamepad = [&] {
        batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Pressed);
        batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Released);
        map(devices, input);
        EXPECT_FALSE(SDL_CursorVisible());
    };

    use_gamepad();
    batch_.motion({10.f, 20.f}, {1.f, 0.f});
    map(devices, input);
    EXPECT_TRUE(SDL_CursorVisible());

    use_gamepad();
    batch_.order.push_back({PhysicalEventKind::Disconnect, 0});
    map(devices, input);
    EXPECT_TRUE(SDL_CursorVisible());

    use_gamepad();
    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    map(devices, input);
    EXPECT_TRUE(SDL_CursorVisible());
}

TEST_F(LogicalPlayerInput, MenuCommandsPublishOwnedPressesAndRepeats) {
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    using enum ButtonState;
    host::Modifiers shift{};
    shift.set_left_shift(true);
    auto key = [&](PhysicalKey code,
                   ButtonState edge,
                   host::Modifiers modifiers = {},
                   bool repeat = false) {
        batch_.button(code, modifiers, edge, repeat);
        map(devices, input);
    };
    key(PhysicalKey::Tab, Pressed, shift);
    key(PhysicalKey::Tab, Pressed, {}, true);
    key(PhysicalKey::Tab, Released);
    key(PhysicalKey::Tab, Pressed, {}, true);
    key(PhysicalKey::GamepadDPadDown, Pressed);
    key(PhysicalKey::Down, Pressed);
    input.repeat_navigation(devices, 0.41);
    key(PhysicalKey::GamepadDPadDown, Released);
    input.repeat_navigation(devices, 0.41);
    input.synchronize(devices, {InputContext::Gameplay}, {});

    ASSERT_EQ(input.commands().size(), 4u);
    for (std::size_t i{}; i < 4; ++i) {
        EXPECT_EQ(input.commands()[i].navigation(),
                  i < 2 ? MenuCommand::Previous : MenuCommand::Down);
    }
}

TEST_F(LogicalPlayerInput, AcceptAndBackPublishOnlyTheirInitialPress) {
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    for (auto const key : {PhysicalKey::Enter, PhysicalKey::Escape}) {
        batch_.button(key, {}, ButtonState::Pressed);
        map(devices, input);
        batch_.button(key, {}, ButtonState::Pressed, true);
        map(devices, input);
        batch_.button(key, {}, ButtonState::Released);
        map(devices, input);
    }

    auto const commands{input.commands()};
    ASSERT_EQ(commands.size(), 2u);
    EXPECT_EQ(commands[0].navigation(), MenuCommand::Accept);
    EXPECT_EQ(commands[1].navigation(), MenuCommand::Back);
}

TEST_F(SdlPlayerInput, RoutesNavigationToPauseOnTheFollowingTurn) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::GeneralPauseKeyboardMouse, PhysicalKey::Escape},
            {FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::LeftShift},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    auto& view{presentation_};
    view.route = {InputContext::Gameplay};
    key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    frame(devices, input);
    ASSERT_EQ(menu_.screen(), MenuScreen::Pause);
    EXPECT_EQ(menu_.focus().pause_item(), host::PauseMenuItem::Resume);

    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    frame(devices, input);
    EXPECT_EQ(view.actions, std::vector{host::PlayerAction::OpenPause});
    EXPECT_TRUE(view.commands.empty());
    EXPECT_EQ(menu_.focus().pause_item(), host::PauseMenuItem::Controls);
    EXPECT_TRUE(input.ship_input().events.empty());
}

TEST_F(SdlPlayerInput, ConfiguredObserverPauseTakesPriorityAndResumesFromMenu) {
    ioj::testing::set_bindings(settings_.bindings,
                               {{FlightMapping::GeneralPauseKeyboardMouse, PhysicalKey::P}});
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    presentation_.route = {InputContext::Observer};
    key_event(SDLK_P, SDL_SCANCODE_P);
    key_event(SDLK_P, SDL_SCANCODE_P, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_EQ(menu_.screen(), MenuScreen::Pause);

    key_event(SDLK_L, SDL_SCANCODE_L);
    key_event(SDLK_P, SDL_SCANCODE_P);
    frame(devices, input);
    EXPECT_EQ(presentation_.actions,
              (std::vector{host::PlayerAction::OpenPause, host::PlayerAction::RequestResume}));
    EXPECT_EQ(menu_.screen(), MenuScreen::Closed);
}

TEST_F(LogicalPlayerInput, CameraLockPreservesSpeedAndDiscardsLookAndReleasedMovement) {
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {.max_speed{72000.f}, .speed_step{8000.f}}};
    input.synchronize(devices, {InputContext::Observer}, {});
    batch_.button(PhysicalKey::D, {}, ButtonState::Pressed);
    batch_.pointer_button({}, PhysicalKey::RightMouseButton, ButtonState::Pressed, 1);
    batch_.pointer_button({}, PhysicalKey::RightMouseButton, ButtonState::Released, 1);
    batch_.motion({}, {20.f, 10.f});
    map(devices, input);
    ASSERT_EQ(input.window_input_mode(), WindowInputMode::RelativeMouse);

    input.set_camera_lock(true);
    batch_.pointer_button({}, PhysicalKey::RightMouseButton, ButtonState::Pressed, 1);
    batch_.motion({}, {30.f, 40.f});
    batch_.wheel({}, 1.f);
    map(devices, input);
    EXPECT_EQ(input.window_input_mode(), WindowInputMode::Pointer);
    auto const locked{input.observer_input()};
    EXPECT_FLOAT_EQ(locked.speed, 58000.f);
    EXPECT_FLOAT_EQ(locked.right, 0.f);
    EXPECT_FLOAT_EQ(locked.yaw, 0.f);
    EXPECT_FLOAT_EQ(locked.pitch, 0.f);

    batch_.button(PhysicalKey::D, {}, ButtonState::Released);
    map(devices, input);
    input.toggle_camera_lock();
    auto const unlocked{input.observer_input()};
    EXPECT_FLOAT_EQ(unlocked.right, 0.f);
    EXPECT_FLOAT_EQ(unlocked.yaw, 0.f);
    EXPECT_FLOAT_EQ(unlocked.pitch, 0.f);

    input.set_camera_lock(true);
    input.synchronize(devices, {InputContext::Menu}, {});
    input.synchronize(devices, {InputContext::Observer}, {});
    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    batch_.order.push_back({PhysicalEventKind::FocusGained, 0});
    batch_.button(PhysicalKey::W, {}, ButtonState::Pressed);
    map(devices, input);
    EXPECT_FLOAT_EQ(input.observer_input().forward, 0.f);
    input.toggle_camera_lock();
    EXPECT_FLOAT_EQ(input.observer_input().forward, 1.f);
}

TEST_F(LogicalPlayerInput, FocusLossClearsHeldActionsAndObserverMotion) {
    ObserverSettings const movement{.max_speed{72000.f}, .speed_step{8000.f}};
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, movement};
    input.synchronize(devices, {InputContext::Observer}, {});
    batch_.pointer_button({}, PhysicalKey::RightMouseButton, ButtonState::Pressed, 1);
    map(devices, input);
    batch_.motion({}, {20.f, 10.f});
    map(devices, input);
    batch_.wheel({}, 1.f);
    map(devices, input);
    batch_.button(PhysicalKey::D, {}, ButtonState::Pressed);
    map(devices, input);
    auto const motion{input.observer_input()};
    EXPECT_FLOAT_EQ(motion.speed, 58000.f);
    EXPECT_FLOAT_EQ(motion.right, 1.f);
    EXPECT_FLOAT_EQ(motion.yaw, 2.f);
    EXPECT_FLOAT_EQ(motion.pitch, -1.f);

    batch_.button(PhysicalKey::LeftShift, {}, ButtonState::Pressed);
    map(devices, input);
    auto const fast{input.observer_input()};
    EXPECT_FLOAT_EQ(fast.speed, 72000.f);

    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    map(devices, input);
    EXPECT_EQ(input.window_input_mode(), WindowInputMode::Pointer);
    auto const stopped{input.observer_input()};
    EXPECT_FLOAT_EQ(stopped.speed, 58000.f);
    EXPECT_FLOAT_EQ(stopped.right, 0.f);
    EXPECT_FLOAT_EQ(stopped.yaw, 0.f);
    EXPECT_FLOAT_EQ(stopped.pitch, 0.f);

    batch_.order.push_back({PhysicalEventKind::FocusGained, 0});
    map(devices, input);
    input.synchronize(devices, {InputContext::Menu}, {});
    input.poll(devices);
    batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Pressed);
    map(devices, input);
    input.repeat_navigation(devices, 0.41);
    ASSERT_EQ(input.commands().size(), 2u);
    EXPECT_EQ(input.commands().front().navigation(), MenuCommand::Down);
    EXPECT_EQ(input.commands().back().navigation(), MenuCommand::Down);
}

TEST_F(SdlPlayerInput, FocusChangesAndButtonsInOnePollRespectEventOrder) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::LeftShift},
            {FlightMapping::FlightBrakeKeyboardMouse, PhysicalKey::S},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    presentation_.route = {InputContext::Gameplay};
    frame(devices, input);
    ASSERT_TRUE(push_focus(SDL_EVENT_WINDOW_FOCUS_LOST));
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    ASSERT_TRUE(push_focus(SDL_EVENT_WINDOW_FOCUS_GAINED));
    key_event(SDLK_S, SDL_SCANCODE_S);
    frame(devices, input);
    EXPECT_TRUE(std::ranges::equal(input.ship_input().events,
                                   std::array{sim::player::PlayerInputKind::BrakePressed}));
}

TEST_F(LogicalPlayerInput, SecondaryFireOnlyEmitsPressEdges) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightFireSecondaryKeyboardMouse, PhysicalKey::MiddleMouseButton},
            {FlightMapping::FlightFireSecondaryGamepad, PhysicalKey::GamepadFaceButtonBottom},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    input.synchronize(devices, {InputContext::Gameplay}, {});
    batch_.pointer_button({}, PhysicalKey::MiddleMouseButton, ButtonState::Pressed, 1);
    batch_.pointer_button({}, PhysicalKey::MiddleMouseButton, ButtonState::Released, 1);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Pressed);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Pressed, true);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Released);
    map(devices, input);
    using enum sim::player::PlayerInputKind;
    EXPECT_TRUE(std::ranges::equal(input.ship_input().events,
                                   std::array{FireSecondaryPressed, FireSecondaryPressed}));
}

TEST_F(LogicalPlayerInput, HeldAxisNeedsANewActivationAcrossContextRebindAndFocus) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightFirePrimaryGamepad, PhysicalKey::GamepadRightTriggerAxis},
            {FlightMapping::FlightFirePrimaryKeyboardMouse, PhysicalKey::LeftMouseButton},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    using enum sim::player::PlayerInputKind;
    auto route = [&](InputContext context) { input.synchronize(devices, {context}, {}); };
    auto sample = [&](float value) {
        batch_.axis(PhysicalKey::GamepadRightTriggerAxis, value);
        map(devices, input);
    };
    route(InputContext::Gameplay);
    sample(0.50f);
    sample(0.45f);
    sample(0.51f);
    route(InputContext::Menu);
    route(InputContext::Gameplay);
    sample(0.9f);
    sample(0.40f);
    sample(0.51f);
    input.refresh_bindings(devices);
    sample(0.7f);
    sample(0.3f);
    sample(0.6f);
    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    map(devices, input);
    sample(0.7f);
    batch_.order.push_back({PhysicalEventKind::FocusGained, 0});
    map(devices, input);
    sample(0.8f);
    sample(0.39f);
    sample(0.6f);
    batch_.pointer_button({}, PhysicalKey::LeftMouseButton, ButtonState::Pressed, 1);
    map(devices, input);
    batch_.order.push_back({PhysicalEventKind::Disconnect, 0});
    map(devices, input);
    batch_.pointer_button({}, PhysicalKey::LeftMouseButton, ButtonState::Released, 1);
    map(devices, input);
    EXPECT_TRUE(std::ranges::equal(input.ship_input().events,
                                   std::array{FirePressed,
                                              FireReleased,
                                              FirePressed,
                                              FireReleased,
                                              FirePressed,
                                              FireReleased,
                                              FirePressed,
                                              FireReleased}));
}

TEST_F(LogicalPlayerInput, RebindingFireToAnAlreadyHeldStickWaitsForNeutral) {
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    input.synchronize(devices, {InputContext::Gameplay}, {});
    auto sample = [&](float value) {
        batch_.axis(PhysicalKey::GamepadRightX, value);
        map(devices, input);
    };
    sample(-0.8f);
    settings_.bindings[FlightMapping::FlightFirePrimaryGamepad] = PhysicalKey::GamepadRightX;
    input.refresh_bindings(devices);
    sample(-0.6f);
    using enum sim::player::PlayerInputKind;
    EXPECT_TRUE(input.ship_input().events.empty());
    sample(-0.4f);
    sample(-0.5f);
    EXPECT_TRUE(std::ranges::equal(input.ship_input().events, std::array{FirePressed}));
    sample(-0.45f);
    EXPECT_TRUE(std::ranges::equal(input.ship_input().events, std::array{FirePressed}));
    sample(-0.4f);
    EXPECT_TRUE(
        std::ranges::equal(input.ship_input().events, std::array{FirePressed, FireReleased}));
}

TEST_F(SdlPlayerInput, UnpluggingVirtualGamepadReleasesFlightButton) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightBoostGamepad, PhysicalKey::GamepadRightShoulder},
            {FlightMapping::FlightAccelerateGamepad, PhysicalKey::GamepadLeftTriggerAxis},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{settings_, {}};
    auto& view{presentation_};
    view.route = {InputContext::Gameplay, false};
    SDL_VirtualJoystickDesc device{};
    SDL_INIT_INTERFACE(&device);
    device.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    device.vendor_id = 0xf00d;
    device.product_id = 0x1234;
    device.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    device.naxes = SDL_GAMEPAD_AXIS_COUNT;
    auto const id{SDL_AttachVirtualJoystick(&device)};
    ASSERT_NE(id, 0u) << SDL_GetError();
    frame(devices, input);
    auto* const gamepad{SDL_GetGamepadFromID(id)};
    ASSERT_NE(gamepad, nullptr) << SDL_GetError();
    auto* const stick{SDL_GetGamepadJoystick(gamepad)};
    ASSERT_TRUE(SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true));
    SDL_UpdateJoysticks();
    frame(devices, input);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostPressed);
    ASSERT_TRUE(SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767));
    SDL_UpdateJoysticks();
    frame(devices, input);
    EXPECT_FLOAT_EQ(input.ship_input().accelerator, 1.f);
    view.route = {InputContext::Menu, true};
    frame(devices, input);
    EXPECT_FLOAT_EQ(input.ship_input().accelerator, 0.f);
    view.route = {InputContext::Gameplay, false};
    frame(devices, input);
    EXPECT_FLOAT_EQ(input.ship_input().accelerator, 1.f);
    EXPECT_TRUE(input.ship_input().events.empty());
    ASSERT_TRUE(SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false));
    SDL_UpdateJoysticks();
    frame(devices, input);
    ASSERT_TRUE(SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true));
    SDL_UpdateJoysticks();
    frame(devices, input);
    ASSERT_TRUE(SDL_DetachVirtualJoystick(id));
    frame(devices, input);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostReleased);
}
}
