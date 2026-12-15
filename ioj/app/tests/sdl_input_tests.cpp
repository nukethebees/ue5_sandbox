#include "app/input/input_system.h"
#include "app/input/physical/physical_input_system.h"
#include "app/native_endpoint.h"
#include <ioj/constrained_numbers.h>
#include <ioj/constrained_strings.h>
#include <ioj/host/messages.h>
#include <ioj/host/unreal_endpoint.h>
#include <ioj/input/input_actions.h>
#include <ioj/input/input_command.h>
#include <ioj/menu/player_menu.h>
#include <ioj/presentation/level_catalog.h>
#include <ioj/presentation/profile_view.h>
#include <ioj/profiles/level_score.h>
#include <ioj/profiles/profile_report.h>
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
    std::vector<PointerAction> pointer;
    std::string text;
    std::optional<ObserverInput> motion;
    std::vector<PlayerAction> actions;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif
}

namespace ioj::tests {
TEST(SettingMessages, AppliesEditsInArrivalOrderUsingTypeLocalIndices) {
    host::UnrealEndpoint endpoint;
    endpoint.edit_setting(GameSetting::VSync, true);
    endpoint.edit_setting(GameSetting::MasterVolume, 0.5f);
    endpoint.edit_setting(GameSetting::VSync, false);

    auto const messages{endpoint.messages()};
    ASSERT_EQ(messages.order.size(), 3u);
    EXPECT_EQ(messages.order[0].index, 0u);
    EXPECT_EQ(messages.order[1].index, 0u);
    EXPECT_EQ(messages.order[2].index, 1u);

    PlayerSettingsView view{};
    GameSettingsEditState draft;
    draft.begin({}, {});
    for (auto const handle : messages.order) {
        ASSERT_TRUE(messages.with_setting_value(handle, [&](auto value) {
            return view.set_setting(draft, handle.setting, value, {});
        }));
        if (handle.setting == GameSetting::VSync) {
            EXPECT_EQ(draft.pending().video.bit_options.vsync(), handle.index == 0);
        }
    }
    EXPECT_FLOAT_EQ(draft.pending().audio.master_volume, 0.5f);
}

TEST(SettingMessagesDeathTest, RejectsFloatForVSyncAtEnqueue) {
    host::UnrealEndpoint endpoint;
    EXPECT_DEATH(endpoint.edit_setting(GameSetting::VSync, 1.0f),
                 "Cannot enqueue VSync: expected Bool, received Float");
}

TEST(CompletionMessages, ProjectsScoreStatusAndResultVisibility) {
    host::NativeEndpoint endpoint;
    profiles::CompletedLevel completed{
        .metadata = {.id = levels::LevelId{"completion"}},
        .reason = sim::RunEndReason::LevelCompleted,
        .winner = Team::Blue,
        .player_team = {},
        .outcome = LevelOutcome::Victory,
        .elapsed_time = {},
        .player_team_kills = 0,
    };
    endpoint.finish_level({completed, false, true});
    completed.player_team = Team::Blue;
    endpoint.finish_level({completed, false, true});
    endpoint.finish_level({completed, true, false});

    auto const messages{endpoint.messages()};
    ASSERT_EQ(messages.completions.size(), 3u);
    EXPECT_EQ(messages.completions[0].score_status, host::ScoreStatus::Unscored);
    EXPECT_EQ(messages.completions[1].score_status, host::ScoreStatus::Scored);
    EXPECT_EQ(messages.completions[2].score_status, host::ScoreStatus::NewBest);
    EXPECT_TRUE(messages.completions[0].show_results);
    EXPECT_FALSE(messages.completions[2].show_results);
}

TEST(ProfileMessages, PublishesFilenameListAndOnlyTheSelectedReport) {
    host::NativeEndpoint endpoint;
    profiles::ProfileReport report{
        .metadata =
            {
                .profile_id = NonEmptyString::make("Pilot--id"),
                .display_name = NonEmptyString::make("Pilot"),
                .created_at = 10,
            },
        .last_played_at = 20,
        .outcomes = {{.outcome_id = "battle_0", .outcome = LevelOutcome::Stopped}},
    };
    endpoint.present_profiles({
        .active_profile_id = "Pilot--id",
        .profile_ids = {"Pilot--id", "Broken--id"},
        .report = std::move(report),
        .error = {},
    });

    auto const messages{endpoint.messages()};
    ASSERT_EQ(messages.profiles.size(), 1u);
    auto const& view{messages.profiles.front()};
    ASSERT_EQ(view.profile_ids.size(), 2u);
    EXPECT_EQ(view.profile_ids[1], "Broken--id");
    ASSERT_TRUE(view.report);
    EXPECT_EQ(view.report->profile_id, "Pilot--id");
    EXPECT_EQ(view.report->last_played_at, 20);
    ASSERT_EQ(view.report->outcomes.size(), 1u);
    EXPECT_EQ(view.report->outcomes.front().outcome_id, "battle_0");
    EXPECT_EQ(view.report->outcomes.front().outcome, LevelOutcome::Stopped);

    endpoint.clear();
    endpoint.present_profiles({
        .active_profile_id = "Pilot--id",
        .profile_ids = {"Pilot--id", "Broken--id"},
        .report = {},
        .error = "Failed to load Broken--id.scm",
    });
    auto const failed{endpoint.messages()};
    ASSERT_EQ(failed.profiles.size(), 1u);
    EXPECT_FALSE(failed.profiles.front().report);
    EXPECT_EQ(failed.profiles.front().error, "Failed to load Broken--id.scm");
}

class SdlPlayerInput : public ::testing::Test {
  protected:
    PlayerMenu menu_;
    host::NativeEndpoint endpoint_;
    host::UnrealEndpoint unreal_;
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
    void frame(InputSystem& input, std::optional<MenuControl> const pointer_hit = {}) {
        auto& view{presentation_};
        endpoint_.clear();
        auto const replies{unreal_.messages()};
        for (auto const handle : replies.order) {
            ASSERT_EQ(handle.kind, host::UnrealMessageKind::Hit);
            ASSERT_TRUE(menu_.activate(replies.hits[handle.index].copy(), {}, {}));
            view.mode = menu_.input_mode();
        }

        input.poll();
        auto const route{
            menu_.presentation().screen == MenuScreen::Pause
                ? InputRoute{InputContext::Menu, !menu_.presentation().navigation_blocked()}
                : view.route};
        input.synchronize(route, view.mode);
        input.map_pending_events();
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
                    if (menu_.presentation().screen == MenuScreen::Pause) {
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

        unreal_.clear();
        auto const outgoing{endpoint_.messages()};
        for (auto const [kind, index] : outgoing.order) {
            switch (kind) {
                case host::NativeMessageKind::Key:
                    if (outgoing.keys[index].kind != host::MenuKeyEventKind::Released) {
                        view.keys.push_back(outgoing.keys[index].key);
                    }
                    break;
                case host::NativeMessageKind::Text:
                    view.text += outgoing.texts[index].text;
                    break;
                case host::NativeMessageKind::Pointer:
                    view.pointer.push_back(outgoing.pointers[index].action);
                    if (pointer_hit && view.pointer.back() == host::PointerAction::Down) {
                        unreal_.hit(*pointer_hit);
                    }
                    break;
                default:
                    ADD_FAILURE();
                    break;
            }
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
    auto push_text(char const* text) -> bool {
        SDL_Event event{};
        event.text.type = SDL_EVENT_TEXT_INPUT;
        event.text.windowID = SDL_GetWindowID(window_);
        event.text.text = text;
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
    constexpr std::array toggle{InputCommand::make_toggle_fullscreen()};
    ioj::testing::set_bindings(settings_.bindings,
                               {{FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::Enter}});
    InputSystem input{*window_, settings_, {}, endpoint_};
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_LALT);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(input);
    EXPECT_TRUE(std::ranges::equal(input.commands(), toggle));

    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(input);
    EXPECT_TRUE(std::ranges::equal(input.commands(),
                                   std::array{InputCommand::make_navigation(MenuCommand::Accept)}));

    presentation_.route = {InputContext::Gameplay};
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_RALT);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN, SDL_KMOD_NONE, false);
    frame(input);
    EXPECT_TRUE(std::ranges::equal(input.commands(), toggle));
    EXPECT_TRUE(input.ship_input().events.empty());
}

TEST_F(SdlPlayerInput, RoutesQueuedInputAcrossMenuFlightViewerAndBenchmark) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightAccelerateKeyboardMouse, PhysicalKey::W},
            {FlightMapping::FlightBoostKeyboardMouse, PhysicalKey::LeftShift},
        });
    InputSystem input{*window_, settings_, {}, endpoint_};
    auto& view{presentation_};
    EXPECT_EQ(input.keyboard().label(PhysicalKey::W),
              SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_SCANCODE_W, SDL_KMOD_NONE, false)));
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    frame(input);
    view.mode = MenuInputMode::TextEntry;
    ASSERT_TRUE(push_text("abc"));
    frame(input);
    EXPECT_EQ(view.commands, std::vector{MenuCommand::Down});
    EXPECT_EQ(view.text, "abc");
    view.mode = MenuInputMode::Navigation;
    key_event(SDLK_TAB,
              SDL_SCANCODE_TAB,
              SDL_KMOD_RSHIFT | SDL_KMOD_LCTRL | SDL_KMOD_RALT | SDL_KMOD_LGUI | SDL_KMOD_CAPS);
    frame(input);
    EXPECT_EQ(view.commands.back(), MenuCommand::Previous);
    key_event(SDLK_TAB, SDL_SCANCODE_TAB, SDL_KMOD_NONE, false);
    key_event(SDLK_TAB,
              SDL_SCANCODE_TAB,
              SDL_KMOD_LSHIFT | SDL_KMOD_RCTRL | SDL_KMOD_LALT | SDL_KMOD_RGUI);
    frame(input);
    EXPECT_EQ(view.commands.back(), MenuCommand::Previous);

    view.route = {InputContext::Gameplay, false};
    key_event(SDLK_Z, SDL_SCANCODE_W);
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    frame(input);
    EXPECT_EQ(input.ship_input().accelerator, 1.f);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostPressed);

    view.route = {InputContext::Observer};
    key_event(SDLK_D, SDL_SCANCODE_D);
    frame(input);
    ASSERT_TRUE(view.motion);
    EXPECT_EQ(view.motion->right, 1.f);
    EXPECT_EQ(input.ship_input().accelerator, 0.f);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostReleased);

    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN, SDL_KMOD_NONE, false);
    view.route = {InputContext::Benchmark};
    view.motion.reset();
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    key_event(SDLK_RETURN, SDL_SCANCODE_RETURN);
    key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    frame(input);
    EXPECT_EQ(view.actions,
              (std::vector{host::PlayerAction::BenchmarkNext,
                           host::PlayerAction::BenchmarkActivate,
                           host::PlayerAction::EndBenchmark}));
    EXPECT_FALSE(view.motion);
    EXPECT_TRUE(view.keys.empty());

    view.route = {InputContext::Menu};
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN, SDL_KMOD_NONE, false);
    view.mode = MenuInputMode::BindingCapture;
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    key_event(SDLK_A, SDL_SCANCODE_UNKNOWN);
    key_event(SDLK_RETURN, SDL_SCANCODE_KP_ENTER);
    frame(input);
    EXPECT_EQ(view.keys, (std::vector<PhysicalKey>{PhysicalKey::Down, PhysicalKey::NumPadEnter}));
    EXPECT_EQ(view.commands.size(), 3u);
}

class LogicalPlayerInput : public SdlPlayerInput {
  protected:
    void map(InputSystem& input) {
        input.map_events(batch_, 0);
        batch_.clear();
    }
    PhysicalInputBatch batch_;
};

TEST_F(SdlPlayerInput, SlateHitChangesHowTheNextKeyInThePollIsMapped) {
    InputSystem input{*window_, settings_, {}, endpoint_};
    ASSERT_TRUE(menu_.activate(levels::authoring::LevelCatalogCategory::BattleViewer, {}, {}));
    ASSERT_TRUE(push_button(SDL_BUTTON_LEFT, true));
    key_event(SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE);
    frame(input, MenuControl::BattleSpeed);
    EXPECT_TRUE(presentation_.text.empty());
    ASSERT_TRUE(input.has_pending_events());
    frame(input);
    EXPECT_EQ(presentation_.text, "\b");
}
TEST(HostMessages, EachTurnReadsTheOtherEndpointsOrderedMessages) {
    host::NativeEndpoint endpoint;
    PlayerMenu menu;
    menu.remember_level("one");
    endpoint.present_menu(menu.presentation());
    menu.remember_level("two");
    menu.open(MenuScreen::Pause);
    endpoint.present_menu(menu.presentation());

    for (unsigned i{}; i < 32; ++i) {
        presentation::LevelCatalog catalog;
        catalog.campaigns.emplace_back().level_ids.emplace_back(std::to_string(i));
        endpoint.present_catalog(std::move(catalog));
    }

    auto const native{endpoint.messages()};
    ASSERT_EQ(native.order.size(), 34u);
    EXPECT_EQ(native.menus[native.order[0].index].state.screen, MenuScreen::Main);
    EXPECT_EQ(native.menus[native.order[1].index].state.selected_level, "two");
    ASSERT_EQ(native.order[2].kind, host::NativeMessageKind::Catalog);
    ASSERT_EQ(native.order.back().kind, host::NativeMessageKind::Catalog);
    for (auto index : {2u, 33u}) {
        auto const& catalog{native.catalogs[native.order[index].index]};
        ASSERT_EQ(catalog.campaigns.size(), 1u);
        ASSERT_EQ(catalog.campaigns.front().level_ids.size(), 1u);
        EXPECT_EQ(catalog.campaigns.front().level_ids.front(), std::to_string(index - 2));
    }

    auto const retained_menu{native.menus.front().state.copy()};
    endpoint.clear();
    EXPECT_EQ(retained_menu.selected_level, "one");

    host::UnrealEndpoint unreal;
    unreal.hit(MenuControl::BattleSpeed);
    unreal.edit_text({MenuControl::BattleSpeed, "2"});
    for (unsigned i{}; i < 32; ++i) {
        unreal.hit({MenuTarget::Kind::Level, std::to_string(i)});
    }

    auto const incoming{unreal.messages()};
    ASSERT_EQ(incoming.order.size(), 34u);
    ASSERT_EQ(incoming.order[0].kind, host::UnrealMessageKind::Hit);
    EXPECT_EQ(incoming.hits[incoming.order[0].index].copy(), MenuTarget{MenuControl::BattleSpeed});
    ASSERT_EQ(incoming.order[1].kind, host::UnrealMessageKind::EditText);
    EXPECT_EQ(incoming.edits[incoming.order[1].index].value, "2");
    ASSERT_EQ(incoming.order.back().kind, host::UnrealMessageKind::Hit);
    auto const retained_target{incoming.hits[incoming.order.back().index].copy()};
    unreal.clear();
    EXPECT_EQ(retained_target.id, "31");
}

TEST_F(LogicalPlayerInput, MenuCommandsPublishOwnedPressesAndRepeats) {
    InputSystem input{*window_, settings_, {}, endpoint_};
    using enum ButtonState;
    host::Modifiers shift{};
    shift.set_left_shift(true);
    auto key = [&](PhysicalKey code,
                   ButtonState edge,
                   host::Modifiers modifiers = {},
                   bool repeat = false) {
        batch_.button(code, modifiers, edge, repeat);
        map(input);
    };
    key(PhysicalKey::Tab, Pressed, shift);
    key(PhysicalKey::Tab, Pressed, {}, true);
    key(PhysicalKey::Tab, Released);
    key(PhysicalKey::Tab, Pressed, {}, true);
    key(PhysicalKey::GamepadDPadDown, Pressed);
    key(PhysicalKey::Down, Pressed);
    input.repeat_navigation(0.41);
    key(PhysicalKey::GamepadDPadDown, Released);
    input.repeat_navigation(0.41);
    input.synchronize({InputContext::Gameplay}, {});

    ASSERT_EQ(input.commands().size(), 4u);
    for (std::size_t i{}; i < 4; ++i) {
        EXPECT_EQ(input.commands()[i].navigation(),
                  i < 2 ? MenuCommand::Previous : MenuCommand::Down);
    }

    input.synchronize({InputContext::Menu}, MenuInputMode::TextEntry);
    key(PhysicalKey::Left, Pressed, shift);
    key(PhysicalKey::Left, Pressed, shift, true);
    key(PhysicalKey::Left, Released);
    auto const raw{endpoint_.messages().keys};
    ASSERT_EQ(raw.size(), 3u);
    EXPECT_EQ(raw[0].kind, host::MenuKeyEventKind::Pressed);
    EXPECT_EQ(raw[0].modifiers, shift);
    EXPECT_EQ(raw[1].kind, host::MenuKeyEventKind::Repeated);
    EXPECT_EQ(raw[2].kind, host::MenuKeyEventKind::Released);
}

TEST_F(LogicalPlayerInput, AcceptAndBackPublishOnlyTheirInitialPress) {
    InputSystem input{*window_, settings_, {}, endpoint_};
    for (auto const key : {PhysicalKey::Enter, PhysicalKey::Escape}) {
        batch_.button(key, {}, ButtonState::Pressed);
        map(input);
        batch_.button(key, {}, ButtonState::Pressed, true);
        map(input);
        batch_.button(key, {}, ButtonState::Released);
        map(input);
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
    InputSystem input{*window_, settings_, {}, endpoint_};
    auto& view{presentation_};
    view.route = {InputContext::Gameplay};
    key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    frame(input);
    ASSERT_EQ(menu_.presentation().screen, MenuScreen::Pause);
    EXPECT_EQ(menu_.presentation().focus.pause_item(), host::PauseMenuItem::Resume);

    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    frame(input);
    EXPECT_EQ(view.actions, std::vector{host::PlayerAction::OpenPause});
    EXPECT_TRUE(view.commands.empty());
    EXPECT_EQ(menu_.presentation().focus.pause_item(), host::PauseMenuItem::Controls);
    EXPECT_TRUE(input.ship_input().events.empty());
}

TEST_F(LogicalPlayerInput, FocusLossClearsHeldActionsAndObserverMotion) {
    ObserverSettings const movement{.max_speed{72000.f}, .speed_step{8000.f}};
    InputSystem input{*window_, settings_, movement, endpoint_};
    input.synchronize({InputContext::Observer}, {});
    batch_.pointer_button({}, PhysicalKey::RightMouseButton, ButtonState::Pressed, 1);
    map(input);
    batch_.motion({}, {20.f, 10.f});
    map(input);
    batch_.wheel({}, 1.f);
    map(input);
    batch_.button(PhysicalKey::D, {}, ButtonState::Pressed);
    map(input);
    auto const motion{input.observer_input()};
    EXPECT_FLOAT_EQ(motion.speed, 58000.f);
    EXPECT_FLOAT_EQ(motion.right, 1.f);
    EXPECT_FLOAT_EQ(motion.yaw, 2.f);
    EXPECT_FLOAT_EQ(motion.pitch, -1.f);

    batch_.button(PhysicalKey::LeftShift, {}, ButtonState::Pressed);
    map(input);
    auto const fast{input.observer_input()};
    EXPECT_FLOAT_EQ(fast.speed, 72000.f);

    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    map(input);
    EXPECT_EQ(input.window_input_mode(), WindowInputMode::Pointer);
    auto const stopped{input.observer_input()};
    EXPECT_FLOAT_EQ(stopped.speed, 58000.f);
    EXPECT_FLOAT_EQ(stopped.right, 0.f);
    EXPECT_FLOAT_EQ(stopped.yaw, 0.f);
    EXPECT_FLOAT_EQ(stopped.pitch, 0.f);

    batch_.order.push_back({PhysicalEventKind::FocusGained, 0});
    map(input);
    input.synchronize({InputContext::Menu}, {});
    input.poll();
    batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Pressed);
    map(input);
    input.repeat_navigation(0.41);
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
    InputSystem input{*window_, settings_, {}, endpoint_};
    presentation_.route = {InputContext::Gameplay};
    frame(input);
    ASSERT_TRUE(push_focus(SDL_EVENT_WINDOW_FOCUS_LOST));
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    ASSERT_TRUE(push_focus(SDL_EVENT_WINDOW_FOCUS_GAINED));
    key_event(SDLK_S, SDL_SCANCODE_S);
    frame(input);
    EXPECT_TRUE(std::ranges::equal(input.ship_input().events,
                                   std::array{sim::player::PlayerInputKind::BrakePressed}));
}

TEST_F(SdlPlayerInput, PointerReleaseFollowsMenuPressAcrossContextChange) {
    InputSystem input{*window_, settings_, {}, endpoint_};
    auto& view{presentation_};
    ASSERT_TRUE(push_button(SDL_BUTTON_LEFT, true));
    frame(input);
    view.route = {InputContext::Gameplay, false};
    ASSERT_TRUE(push_button(SDL_BUTTON_LEFT, false));
    frame(input);
    EXPECT_EQ(
        view.pointer,
        (std::vector<host::PointerAction>{host::PointerAction::Down, host::PointerAction::Up}));

    view.route = {InputContext::Observer};
    ASSERT_TRUE(push_button(SDL_BUTTON_RIGHT, true));
    frame(input);
    ASSERT_TRUE(view.motion);
    EXPECT_EQ(input.window_input_mode(), WindowInputMode::RelativeMouse);
    EXPECT_EQ(view.pointer.size(), 2u);

    settings_.bindings[FlightMapping::GeneralPauseKeyboardMouse] = PhysicalKey::MiddleMouseButton;
    view.route = {InputContext::Gameplay, false};
    ASSERT_TRUE(push_button(SDL_BUTTON_MIDDLE, true));
    frame(input);
    view.route = {InputContext::Menu, true};
    ASSERT_TRUE(push_button(SDL_BUTTON_MIDDLE, false));
    frame(input);
    ASSERT_TRUE(push_button(SDL_BUTTON_MIDDLE, true));
    frame(input);
    EXPECT_EQ(view.actions,
              (std::vector{host::PlayerAction::OpenPause, host::PlayerAction::RequestResume}));
    EXPECT_EQ(view.pointer.size(), 2u);

    ASSERT_TRUE(push_button(SDL_BUTTON_MIDDLE, false));
    frame(input);
    view.route.resume_available = false;
    ASSERT_TRUE(push_button(SDL_BUTTON_MIDDLE, true));
    frame(input);
    EXPECT_EQ(view.pointer.back(), host::PointerAction::Down);
    EXPECT_EQ(view.actions.size(), 2u);
}

TEST_F(LogicalPlayerInput, SecondaryFireOnlyEmitsPressEdges) {
    ioj::testing::set_bindings(
        settings_.bindings,
        {
            {FlightMapping::FlightFireSecondaryKeyboardMouse, PhysicalKey::MiddleMouseButton},
            {FlightMapping::FlightFireSecondaryGamepad, PhysicalKey::GamepadFaceButtonBottom},
        });
    InputSystem input{*window_, settings_, {}, endpoint_};
    input.synchronize({InputContext::Gameplay}, {});
    batch_.pointer_button({}, PhysicalKey::MiddleMouseButton, ButtonState::Pressed, 1);
    batch_.pointer_button({}, PhysicalKey::MiddleMouseButton, ButtonState::Released, 1);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Pressed);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Pressed, true);
    batch_.button(PhysicalKey::GamepadFaceButtonBottom, {}, ButtonState::Released);
    map(input);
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
    InputSystem input{*window_, settings_, {}, endpoint_};
    using enum sim::player::PlayerInputKind;
    auto route = [&](InputContext context) { input.synchronize({context}, {}); };
    auto sample = [&](float value) {
        batch_.axis(PhysicalKey::GamepadRightTriggerAxis, value);
        map(input);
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
    input.refresh_bindings();
    sample(0.7f);
    sample(0.3f);
    sample(0.6f);
    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    map(input);
    sample(0.7f);
    batch_.order.push_back({PhysicalEventKind::FocusGained, 0});
    map(input);
    sample(0.8f);
    sample(0.39f);
    sample(0.6f);
    batch_.pointer_button({}, PhysicalKey::LeftMouseButton, ButtonState::Pressed, 1);
    map(input);
    batch_.order.push_back({PhysicalEventKind::Disconnect, 0});
    map(input);
    batch_.pointer_button({}, PhysicalKey::LeftMouseButton, ButtonState::Released, 1);
    map(input);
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
    InputSystem input{*window_, settings_, {}, endpoint_};
    input.synchronize({InputContext::Gameplay}, {});
    auto sample = [&](float value) {
        batch_.axis(PhysicalKey::GamepadRightX, value);
        map(input);
    };
    sample(-0.8f);
    settings_.bindings[FlightMapping::FlightFirePrimaryGamepad] = PhysicalKey::GamepadRightX;
    input.refresh_bindings();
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
    InputSystem input{*window_, settings_, {}, endpoint_};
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
    frame(input);
    auto* const gamepad{SDL_GetGamepadFromID(id)};
    ASSERT_NE(gamepad, nullptr) << SDL_GetError();
    auto* const stick{SDL_GetGamepadJoystick(gamepad)};
    ASSERT_TRUE(SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true));
    SDL_UpdateJoysticks();
    frame(input);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostPressed);
    ASSERT_TRUE(SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767));
    SDL_UpdateJoysticks();
    frame(input);
    EXPECT_FLOAT_EQ(input.ship_input().accelerator, 1.f);
    view.route = {InputContext::Menu, true};
    frame(input);
    EXPECT_FLOAT_EQ(input.ship_input().accelerator, 0.f);
    view.route = {InputContext::Gameplay, false};
    frame(input);
    EXPECT_FLOAT_EQ(input.ship_input().accelerator, 1.f);
    EXPECT_TRUE(input.ship_input().events.empty());
    ASSERT_TRUE(SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false));
    SDL_UpdateJoysticks();
    frame(input);
    ASSERT_TRUE(SDL_SetJoystickVirtualButton(stick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true));
    SDL_UpdateJoysticks();
    frame(input);
    ASSERT_TRUE(SDL_DetachVirtualJoystick(id));
    frame(input);
    ASSERT_EQ(input.ship_input().events.size(), 1u);
    EXPECT_EQ(input.ship_input().events.front(), sim::player::PlayerInputKind::BoostReleased);
}
}
