#include <ioj/constrained_numbers.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_system.h>
#include <ioj/input/physical/physical_input_system.h>
#include <ioj/settings/application_settings.h>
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
    InputContext route{};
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
        input.poll(*window_, devices);
        auto const route{view.route};
        input.synchronize(*window_, devices, route, settings_);
        input.map_pending_events(devices, settings_);
        view.actions.append_range(input.commands());
        view.motion.reset();
        if (route == InputContext::Observer) {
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

TEST_F(SdlPlayerInput, AltEnterConsumesEnter) {
    constexpr std::array toggle{host::PlayerAction::ToggleFullscreen};
    ioj::testing::set_bindings(settings_.bindings,
                               {{FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::Enter}});
    PhysicalInputSystem devices{*window_};
    InputSystem input{{}};
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_TRUE(std::ranges::equal(input.commands(), toggle));

    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_TRUE(input.commands().empty());

    presentation_.route = InputContext::Gameplay;
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_RALT);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(devices, input);
    EXPECT_TRUE(std::ranges::equal(input.commands(), toggle));
    EXPECT_TRUE(input.ship_input().events.empty());
}

TEST_F(SdlPlayerInput, RoutesQueuedInputAcrossFlightAndObserver) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightAccelerateKeyboardMouse, PhysicalKey::W},
            {FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::LeftShift},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{{}};
    auto& view{presentation_};
    view.route = InputContext::Gameplay;
    key_event(SDLK_Z, SDL_SCANCODE_W);
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    frame(devices, input);
    EXPECT_EQ(input.ship_input().accelerator, 1.f);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostPressed);

    view.route = InputContext::Observer;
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
}

class LogicalPlayerInput : public SdlPlayerInput {
  protected:
    void map(PhysicalInputSystem& devices, InputSystem& input) {
        input.map_events(devices, batch_, settings_);
        batch_.clear();
    }
    PhysicalInputBatch batch_;
};

TEST_F(LogicalPlayerInput, NativeCursorReturnsOnMouseMotionFocusLossOrGamepadDisconnect) {
    PhysicalInputSystem devices{*window_};
    InputSystem input{{}};
    input.synchronize(*window_, devices, InputContext::Inactive, settings_);
    EXPECT_TRUE(SDL_CursorVisible());

    auto const use_gamepad = [&] {
        batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Pressed);
        batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Released);
        map(devices, input);
        EXPECT_FALSE(SDL_CursorVisible());
    };

    use_gamepad();
    batch_.motion({1.f, 0.f});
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

TEST_F(LogicalPlayerInput, ConfiguredPauseProducesOneTogglePerPress) {
    settings_.bindings[FlightMapping::GeneralPauseKeyboardMouse] = PhysicalKey::Escape;
    settings_.bindings[FlightMapping::GeneralPauseGamepad] = PhysicalKey::GamepadSpecialRight;
    PhysicalInputSystem devices{*window_};
    InputSystem input{{}};
    input.synchronize(*window_, devices, InputContext::Gameplay, settings_);
    for (auto key : {PhysicalKey::Escape, PhysicalKey::GamepadSpecialRight}) {
        batch_.button(key, {}, ButtonState::Pressed);
        batch_.button(key, {}, ButtonState::Pressed);
        batch_.button(key, {}, ButtonState::Released);
    }
    map(devices, input);
    using enum host::PlayerAction;
    EXPECT_TRUE(std::ranges::equal(input.commands(),
                                   std::array{ToggleSimulationPause, ToggleSimulationPause}));
}

TEST_F(LogicalPlayerInput, CameraLockPreservesSpeedAndDiscardsLookAndReleasedMovement) {
    PhysicalInputSystem devices{*window_};
    InputSystem input{{.max_speed{72000.f}, .speed_step{8000.f}}};
    input.synchronize(*window_, devices, InputContext::Observer, settings_);
    batch_.button(PhysicalKey::D, {}, ButtonState::Pressed);
    batch_.button(PhysicalKey::RightMouseButton, {}, ButtonState::Pressed);
    batch_.button(PhysicalKey::RightMouseButton, {}, ButtonState::Released);
    batch_.motion({20.f, 10.f});
    map(devices, input);
    ASSERT_EQ(input.window_input_mode(), WindowInputMode::RelativeMouse);

    input.set_camera_lock(true);
    batch_.button(PhysicalKey::RightMouseButton, {}, ButtonState::Pressed);
    batch_.motion({30.f, 40.f});
    batch_.wheel(1.f);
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
    input.synchronize(*window_, devices, InputContext::Inactive, settings_);
    input.synchronize(*window_, devices, InputContext::Observer, settings_);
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
    InputSystem input{movement};
    input.synchronize(*window_, devices, InputContext::Observer, settings_);
    batch_.button(PhysicalKey::RightMouseButton, {}, ButtonState::Pressed);
    map(devices, input);
    batch_.motion({20.f, 10.f});
    map(devices, input);
    batch_.wheel(1.f);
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
    input.synchronize(*window_, devices, InputContext::Inactive, settings_);
    input.poll(*window_, devices);
    batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Pressed);
    map(devices, input);
    EXPECT_TRUE(input.commands().empty());
}

TEST_F(SdlPlayerInput, FocusChangesAndButtonsInOnePollRespectEventOrder) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::LeftShift},
            {FlightMapping::FlightBrakeKeyboardMouse, PhysicalKey::S},
        });
    PhysicalInputSystem devices{*window_};
    InputSystem input{{}};
    presentation_.route = InputContext::Gameplay;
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
    InputSystem input{{}};
    input.synchronize(*window_, devices, InputContext::Gameplay, settings_);
    batch_.button(PhysicalKey::MiddleMouseButton, {}, ButtonState::Pressed);
    batch_.button(PhysicalKey::MiddleMouseButton, {}, ButtonState::Released);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Pressed);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Pressed);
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
    InputSystem input{{}};
    using enum sim::player::PlayerInputKind;
    auto route = [&](InputContext context) {
        input.synchronize(*window_, devices, context, settings_);
    };
    auto sample = [&](float value) {
        batch_.axis(PhysicalKey::GamepadRightTriggerAxis, value);
        map(devices, input);
    };
    route(InputContext::Gameplay);
    sample(0.50f);
    sample(0.45f);
    sample(0.51f);
    route(InputContext::Inactive);
    route(InputContext::Gameplay);
    sample(0.9f);
    sample(0.40f);
    sample(0.51f);
    input.refresh_bindings(devices, settings_);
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
    batch_.button(PhysicalKey::LeftMouseButton, {}, ButtonState::Pressed);
    map(devices, input);
    batch_.order.push_back({PhysicalEventKind::Disconnect, 0});
    map(devices, input);
    batch_.button(PhysicalKey::LeftMouseButton, {}, ButtonState::Released);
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
    InputSystem input{{}};
    input.synchronize(*window_, devices, InputContext::Gameplay, settings_);
    auto sample = [&](float value) {
        batch_.axis(PhysicalKey::GamepadRightX, value);
        map(devices, input);
    };
    sample(-0.8f);
    settings_.bindings[FlightMapping::FlightFirePrimaryGamepad] = PhysicalKey::GamepadRightX;
    input.refresh_bindings(devices, settings_);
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
    InputSystem input{{}};
    auto& view{presentation_};
    view.route = InputContext::Gameplay;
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
    view.route = InputContext::Inactive;
    frame(devices, input);
    EXPECT_FLOAT_EQ(input.ship_input().accelerator, 0.f);
    view.route = InputContext::Gameplay;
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
