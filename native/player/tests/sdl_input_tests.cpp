#include "player/input/input_system.h"
#include "player/native_endpoint.h"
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
#include <ioj/settings/game_settings_edit_state.h>
#include <ioj/settings/player_settings_view.h>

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
struct Presentation {
    InputRoute route;
    MenuInputMode mode{};
    std::vector<MenuCommand> commands;
    std::vector<PhysicalKey> keys;
    std::vector<PointerAction> pointer;
    std::string text;
    std::optional<ViewerMotion> motion;
    std::vector<PlayerAction> actions;
};
Presentation presentation;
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
        .total_simulation_duration_seconds = 3.0,
        .total_kills = 7,
        .outcomes = {{.outcome_id = "battle_0", .display_name = "Battle", .kills = 7}},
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
    EXPECT_EQ(view.report->display_name, "Pilot");
    EXPECT_EQ(view.report->total_kills, 7u);
    EXPECT_EQ(view.report->last_played_at, 20);
    EXPECT_DOUBLE_EQ(view.report->total_simulation_duration_seconds, 3.0);
    ASSERT_EQ(view.report->outcomes.size(), 1u);
    EXPECT_EQ(view.report->outcomes.front().outcome_id, "battle_0");
    EXPECT_TRUE(view.error.empty());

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
    EXPECT_EQ(failed.profiles.front().profile_ids.size(), 2u);
}

class SdlPlayerInput : public ::testing::Test {
  protected:
    PlayerMenu menu_;
    host::NativeEndpoint endpoint_;
    host::UnrealEndpoint unreal_;
    std::vector<MenuTarget> pause_focus_;
    void SetUp() override {
        SDL_SetMainReady();
        ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) << SDL_GetError();
        host::tests::presentation = {};
        window_ = SDL_CreateWindow("Input test", 100, 100, 0);
        ASSERT_NE(window_, nullptr) << SDL_GetError();
        ASSERT_EQ(SDL_GetKeyboardFocus(), window_);
    }
    void TearDown() override {
        SDL_DestroyWindow(window_);
        SDL_Quit();
    }
    void frame(InputSystem& input, std::optional<MenuControl> const pointer_hit = {}) {
        auto& view{host::tests::presentation};
        endpoint_.clear();
        auto const replies{unreal_.messages()};
        for (auto const handle : replies.order) {
            ASSERT_EQ(handle.kind, host::UnrealMessageKind::Hit);
            ASSERT_TRUE(menu_.activate(replies.hits[handle.index].copy(), {}, {}));
            view.mode = menu_.input_mode();
        }

        input.poll();
        do {
            auto const route{
                menu_.presentation().screen == MenuScreen::Pause
                    ? InputRoute{InputContext::Menu, !menu_.presentation().navigation_blocked()}
                    : view.route};
            input.synchronize(route, view.mode);
            auto const awaiting_slate{input.map_pending_events()};
            for (auto const& command : input.commands()) {
                switch (command.kind()) {
                    case InputCommandKind::Action: {
                        auto const action{command.action()};
                        view.actions.push_back(action);
                        if (action == host::PlayerAction::OpenPause) {
                            menu_.open(MenuScreen::Pause);
                            pause_focus_.push_back(menu_.presentation().focus);
                        } else if (action == host::PlayerAction::RequestResume) {
                            menu_.open(MenuScreen::Closed);
                        }
                        break;
                    }
                    case InputCommandKind::Navigation: {
                        auto const navigation{command.navigation()};
                        if (menu_.presentation().screen == MenuScreen::Pause) {
                            menu_.navigate_pause(navigation);
                            pause_focus_.push_back(menu_.presentation().focus);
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
            input.clear_commands();
            if (awaiting_slate) {
                break;
            }
        } while (input.has_pending_events());
        input.publish_viewer_step(0.016);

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
                case host::NativeMessageKind::Viewer:
                    view.motion = outgoing.viewer_steps[index].motion;
                    break;
                default:
                    ADD_FAILURE();
                    break;
            }
        }
    }
    void key_event(SDL_Keycode key,
                   SDL_Scancode scancode,
                   SDL_Keymod modifiers = SDL_KMOD_NONE,
                   bool down = true) {
        // NOLINTBEGIN(ioj-no-union) -- SDL_Event
        SDL_Event event{};
        event.key.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = SDL_GetWindowID(window_);
        event.key.scancode = scancode;
        event.key.key = key;
        event.key.down = down;
        event.key.mod = modifiers;
        ASSERT_TRUE(SDL_PushEvent(&event));
        // NOLINTEND(ioj-no-union)
    }
    ControlsSettings settings_{};
    SDL_Window* window_{};
};

TEST_F(SdlPlayerInput, RoutesQueuedInputAcrossMenuFlightViewerAndBenchmark) {
    InputSystem input{*window_, settings_, endpoint_};
    auto& view{host::tests::presentation};
    EXPECT_EQ(input.keyboard().label(PhysicalKey::W),
              SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_SCANCODE_W, SDL_KMOD_NONE, false)));
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    frame(input);
    view.mode = MenuInputMode::TextEntry;
    // NOLINTBEGIN(ioj-no-union) -- SDL_Event
    SDL_Event text{};
    text.text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = SDL_GetWindowID(window_);
    text.text.text = "abc";
    ASSERT_TRUE(SDL_PushEvent(&text));
    // NOLINTEND(ioj-no-union)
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
    PlayerMenu menu;
    PlayerSettingsView settings{};
    ASSERT_TRUE(menu.navigate(MenuCommand::Up, settings, {}));
    EXPECT_EQ(menu.presentation().focus, MenuTarget{MainMenuItem::Quit});
    ASSERT_TRUE(menu.navigate(MenuCommand::Down, settings, {}));
    EXPECT_EQ(menu.presentation().focus, MenuTarget{MainMenuItem::SelectLevel});

    using Category = levels::authoring::LevelCatalogCategory;
    menu.replace_catalog({{"battle", Category::BattleViewer, true}}, settings);
    ASSERT_TRUE(menu.activate(Category::Benchmark, settings, {}));
    ASSERT_TRUE(menu.navigate(MenuCommand::Down, settings, {}));
    EXPECT_EQ(menu.presentation().focus, (MenuTarget{MenuTarget::Kind::Level, "battle"}));
    ASSERT_TRUE(menu.navigate(MenuCommand::Up, settings, {}));
    EXPECT_EQ(menu.presentation().focus, MenuTarget{Category::Benchmark});

    menu.select_page(MainMenuItem::Audio);
    ASSERT_TRUE(menu.settings_draft().set_setting(GameSetting::MasterVolume, 0.4f));
    auto const target{menu.activate(MainMenuItem::Controls, settings, {})};
    ASSERT_TRUE(target);
    ASSERT_TRUE(menu.confirm_navigation(MenuDestination::make_page(target->target.page())));
    EXPECT_EQ(menu.presentation().page, MainMenuItem::Audio);
    EXPECT_EQ(menu.presentation().transaction, SettingsTransaction::ConfirmLeave);
    EXPECT_EQ(menu.presentation().focus, MenuTarget{MenuControl::Save});
    ASSERT_TRUE(menu.navigate(MenuCommand::Back, settings, {}));
    menu.dismiss_settings_prompt();
    menu.close_settings_prompt(SettingsPromptResult::Stay);
    EXPECT_EQ(menu.presentation().focus, MenuTarget{MainMenuItem::Audio});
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
    InputSystem input{*window_, settings_, endpoint_};
    ASSERT_TRUE(menu_.activate(levels::authoring::LevelCatalogCategory::BattleViewer, {}, {}));
    // NOLINTBEGIN(ioj-no-union) -- SDL_Event
    SDL_Event pointer{};
    pointer.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    pointer.button.windowID = SDL_GetWindowID(window_);
    pointer.button.button = SDL_BUTTON_LEFT;
    pointer.button.down = true;
    ASSERT_TRUE(SDL_PushEvent(&pointer));
    // NOLINTEND(ioj-no-union)
    key_event(SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE);
    frame(input, MenuControl::BattleSpeed);
    EXPECT_TRUE(host::tests::presentation.text.empty());
    ASSERT_TRUE(input.has_pending_events());
    frame(input);
    EXPECT_EQ(host::tests::presentation.text, "\b");
}
TEST_F(SdlPlayerInput, EachTurnReadsTheOtherEndpointsOrderedMessages) {
    endpoint_.clear();
    menu_.remember_level("one");
    endpoint_.present_menu(menu_.presentation());
    menu_.remember_level("two");
    menu_.open(MenuScreen::Pause);
    endpoint_.present_menu(menu_.presentation());

    for (unsigned i{}; i < 32; ++i) {
        auto const id{std::to_string(i)};
        presentation::LevelCatalog catalog;
        auto& row{catalog.levels.emplace_back()};
        row.script = id;
        row.metadata.emplace().id.value = id;
        row.prerequisites.criteria.push_back({levels::LevelId{id}, true});
        catalog.campaigns.emplace_back().level_ids.emplace_back(id);
        endpoint_.present_catalog(std::move(catalog));
    }

    unreal_.clear();
    auto const native{endpoint_.messages()};
    ASSERT_EQ(native.order.size(), 34u);
    EXPECT_EQ(native.menus[native.order[0].index].state.screen, MenuScreen::Main);
    EXPECT_EQ(native.menus[native.order[1].index].state.screen, MenuScreen::Pause);
    for (std::size_t i{}; i < native.catalogs.size(); ++i) {
        auto const id{std::to_string(i)};
        auto const handle{native.order[i + 2]};
        ASSERT_EQ(handle.kind, host::NativeMessageKind::Catalog);
        ASSERT_EQ(handle.index, i);
        auto const& catalog{native.catalogs[i]};
        ASSERT_EQ(catalog.levels.size(), 1u);
        auto const& row{catalog.levels.front()};
        ASSERT_TRUE(row.metadata);
        EXPECT_EQ(row.metadata->id, id);
        EXPECT_EQ(row.script, id);
        ASSERT_EQ(row.prerequisites.size(), 1u);
        EXPECT_EQ(row.prerequisites.front().level_id, id);
        ASSERT_EQ(catalog.campaigns.size(), 1u);
        ASSERT_EQ(catalog.campaigns.front().level_ids.size(), 1u);
        EXPECT_EQ(catalog.campaigns.front().level_ids.front(), id);
    }
    auto const retained_menu{native.menus.front().state.copy()};
    EXPECT_EQ(native.menus.back().state.selected_level, "two");
    unreal_.hit(MenuControl::BattleSpeed);
    unreal_.edit_text({MenuControl::BattleSpeed, "2"});
    unreal_.hit(MenuControl::Launch);
    for (unsigned i{}; i < 32; ++i) {
        unreal_.hit({MenuTarget::Kind::Level, std::to_string(i)});
    }

    endpoint_.clear();
    auto const incoming{unreal_.messages()};
    EXPECT_EQ(retained_menu.selected_level, "one");
    ASSERT_EQ(incoming.order.size(), 35u);
    EXPECT_EQ(incoming.order[0].kind, host::UnrealMessageKind::Hit);
    EXPECT_EQ(incoming.hits[incoming.order[0].index].copy(), MenuTarget{MenuControl::BattleSpeed});
    EXPECT_EQ(incoming.order[1].kind, host::UnrealMessageKind::EditText);
    EXPECT_EQ(incoming.edits[incoming.order[1].index].value, "2");
    EXPECT_EQ(incoming.order[2].kind, host::UnrealMessageKind::Hit);
    EXPECT_EQ(incoming.hits[incoming.order[2].index].copy(), MenuTarget{MenuControl::Launch});

    for (std::size_t i{3}; i < incoming.order.size(); ++i) {
        auto const handle{incoming.order[i]};
        ASSERT_EQ(handle.kind, host::UnrealMessageKind::Hit);
        EXPECT_EQ(incoming.hits[handle.index].id, std::to_string(i - 3));
    }
    auto const retained_target{incoming.hits.back().copy()};
    unreal_.clear();
    EXPECT_EQ(retained_target.id, "31");
    EXPECT_TRUE(endpoint_.messages().order.empty());
    endpoint_.clear();
    EXPECT_TRUE(unreal_.messages().order.empty());
}

TEST_F(LogicalPlayerInput, MenuCommandsPublishOwnedPressesAndRepeats) {
    InputSystem input{*window_, settings_, endpoint_};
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
    auto const& transitions{input.state().transitions};
    ASSERT_EQ(transitions.size(), 4u);
    for (std::size_t i{}; i < 4; ++i) {
        EXPECT_EQ(input.commands()[i].navigation(),
                  i < 2 ? MenuCommand::Previous : MenuCommand::Down);
        EXPECT_EQ(transitions[i].action,
                  i < 2 ? DigitalAction::MenuPrevious : DigitalAction::MenuDown);
        EXPECT_EQ(transitions[i].state, i % 2 == 0 ? Pressed : Released);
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
    InputSystem input{*window_, settings_, endpoint_};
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

TEST_F(SdlPlayerInput, PauseReroutesTheNextEventInTheSamePoll) {
    InputSystem input{*window_, settings_, endpoint_};
    auto& view{host::tests::presentation};
    view.route = {InputContext::Gameplay};
    key_event(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    key_event(SDLK_DOWN, SDL_SCANCODE_DOWN);
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    frame(input);
    EXPECT_EQ(view.actions, std::vector{host::PlayerAction::OpenPause});
    EXPECT_TRUE(view.commands.empty());
    EXPECT_EQ(menu_.presentation().focus.pause_item(), host::PauseMenuItem::Controls);
    EXPECT_EQ(
        pause_focus_,
        (std::vector<MenuTarget>{host::PauseMenuItem::Resume, host::PauseMenuItem::Controls}));
    EXPECT_TRUE(input.ship_input().events.empty());
}

TEST_F(LogicalPlayerInput, FocusLossClearsHeldActionsAndObserverMotion) {
    InputSystem input{*window_, settings_, endpoint_};
    input.synchronize({InputContext::Observer}, {});
    batch_.pointer_button({}, PhysicalKey::RightMouseButton, ButtonState::Pressed, 1);
    map(input);
    batch_.motion({}, {20.f, 10.f});
    map(input);
    batch_.wheel({}, 1.f);
    map(input);
    batch_.button(PhysicalKey::D, {}, ButtonState::Pressed);
    map(input);
    EXPECT_TRUE(input.state().held.observer_right());
    input.publish_viewer_step(0.016);
    auto const steps{endpoint_.messages().viewer_steps};
    ASSERT_EQ(steps.size(), 1u);
    EXPECT_FLOAT_EQ(steps.front().motion.speed, 150000.f);
    EXPECT_EQ(input.state().axes_2d[Axis2DAction::ObserverLookDelta], (Vector2f{20.f, -10.f}));
    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    map(input);
    EXPECT_FALSE(input.relative_mouse());
    EXPECT_FALSE(input.state().held.observer_right());
    EXPECT_EQ(input.state().axes_2d[Axis2DAction::ObserverLookDelta], Vector2f{});

    batch_.order.push_back({PhysicalEventKind::FocusGained, 0});
    map(input);
    input.synchronize({InputContext::Menu}, {});
    input.clear_commands();
    batch_.button(PhysicalKey::GamepadDPadDown, {}, ButtonState::Pressed);
    map(input);
    input.repeat_navigation(0.41);
    ASSERT_EQ(input.commands().size(), 2u);
    EXPECT_EQ(input.commands().front().navigation(), MenuCommand::Down);
    EXPECT_EQ(input.commands().back().navigation(), MenuCommand::Down);
}

TEST_F(SdlPlayerInput, FocusChangesAndButtonsInOnePollRespectEventOrder) {
    InputSystem input{*window_, settings_, endpoint_};
    host::tests::presentation.route = {InputContext::Gameplay};
    frame(input);
    auto focus = [&](SDL_EventType kind) {
        // NOLINTBEGIN(ioj-no-union) -- SDL_Event
        SDL_Event event{};
        event.window.type = kind;
        event.window.windowID = SDL_GetWindowID(window_);
        ASSERT_TRUE(SDL_PushEvent(&event));
        // NOLINTEND(ioj-no-union)
    };

    focus(SDL_EVENT_WINDOW_FOCUS_LOST);
    key_event(SDLK_LSHIFT, SDL_SCANCODE_LSHIFT);
    focus(SDL_EVENT_WINDOW_FOCUS_GAINED);
    key_event(SDLK_S, SDL_SCANCODE_S);
    frame(input);
    EXPECT_TRUE(std::ranges::equal(input.ship_input().events,
                                   std::array{sim::player::PlayerInputKind::BrakePressed}));
}

TEST_F(SdlPlayerInput, PointerReleaseFollowsMenuPressAcrossContextChange) {
    InputSystem input{*window_, settings_, endpoint_};
    auto& view{host::tests::presentation};
    // NOLINTBEGIN(ioj-no-union) -- SDL_Event
    SDL_Event event{};
    event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.windowID = SDL_GetWindowID(window_);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = true;
    ASSERT_TRUE(SDL_PushEvent(&event));
    frame(input);
    view.route = {InputContext::Gameplay, false};
    event.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down = false;
    ASSERT_TRUE(SDL_PushEvent(&event));
    frame(input);
    EXPECT_EQ(
        view.pointer,
        (std::vector<host::PointerAction>{host::PointerAction::Down, host::PointerAction::Up}));

    view.route = {InputContext::Observer};
    event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_RIGHT;
    event.button.down = true;
    ASSERT_TRUE(SDL_PushEvent(&event));
    frame(input);
    ASSERT_TRUE(view.motion);
    EXPECT_TRUE(input.relative_mouse());
    EXPECT_EQ(view.pointer.size(), 2u);

    settings_.bindings[FlightMapping::GeneralPauseKeyboardMouse] = PhysicalKey::MiddleMouseButton;
    view.route = {InputContext::Gameplay, false};
    event.button.button = SDL_BUTTON_MIDDLE;
    ASSERT_TRUE(SDL_PushEvent(&event));
    frame(input);
    view.route = {InputContext::Menu, true};
    event.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down = false;
    ASSERT_TRUE(SDL_PushEvent(&event));
    frame(input);
    event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.down = true;
    ASSERT_TRUE(SDL_PushEvent(&event));
    frame(input);
    EXPECT_EQ(view.actions,
              (std::vector{host::PlayerAction::OpenPause, host::PlayerAction::RequestResume}));
    EXPECT_EQ(view.pointer.size(), 2u);

    event.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down = false;
    ASSERT_TRUE(SDL_PushEvent(&event));
    frame(input);
    event.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.down = true;
    view.route.resume_available = false;
    ASSERT_TRUE(SDL_PushEvent(&event));
    // NOLINTEND(ioj-no-union)
    frame(input);
    EXPECT_EQ(view.pointer.back(), host::PointerAction::Down);
    EXPECT_EQ(view.actions.size(), 2u);
}

TEST_F(LogicalPlayerInput, HeldAxisNeedsANewActivationAcrossContextRebindAndFocus) {
    InputSystem input{*window_, settings_, endpoint_};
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
    EXPECT_FALSE(input.state().held.fire());
    sample(0.40f);
    sample(0.51f);
    input.refresh_bindings();
    sample(0.7f);
    EXPECT_FALSE(input.state().held.fire());
    sample(0.3f);
    sample(0.6f);
    batch_.order.push_back({PhysicalEventKind::FocusLost, 0});
    map(input);
    sample(0.7f);
    batch_.order.push_back({PhysicalEventKind::FocusGained, 0});
    map(input);
    sample(0.8f);
    EXPECT_FALSE(input.state().held.fire());
    sample(0.39f);
    sample(0.6f);
    batch_.pointer_button({}, PhysicalKey::LeftMouseButton, ButtonState::Pressed, 1);
    map(input);
    batch_.order.push_back({PhysicalEventKind::Disconnect, 0});
    map(input);
    EXPECT_TRUE(input.state().held.fire());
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
    InputSystem input{*window_, settings_, endpoint_};
    input.synchronize({InputContext::Gameplay}, {});
    auto sample = [&](float value) {
        batch_.axis(PhysicalKey::GamepadRightX, value);
        map(input);
    };
    sample(-0.8f);
    settings_.bindings[FlightMapping::FlightFirePrimaryGamepad] = PhysicalKey::GamepadRightX;
    input.refresh_bindings();
    sample(-0.6f);
    EXPECT_TRUE(input.state().transitions.empty());
    sample(-0.4f);
    sample(-0.5f);
    EXPECT_TRUE(input.state().held.fire());
    sample(-0.45f);
    EXPECT_TRUE(input.state().held.fire());
    sample(-0.4f);
    EXPECT_FALSE(input.state().held.fire());
}

TEST_F(SdlPlayerInput, UnpluggingVirtualGamepadReleasesFlightButton) {
    InputSystem input{*window_, settings_, endpoint_};
    auto& view{host::tests::presentation};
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
