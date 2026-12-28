#include "app/active_level.h"
#include "app/application_queue.h"
#include "app/application_work.h"
#include "app/input/physical/physical_input_batch.h"
#include "app/menu_ui.h"
#include "app/window.h"
#include <ioj/constrained_numbers.h>
#include <ioj/enum_traits.h>
#include <ioj/input/logical/actions.h>
#include <ioj/input/physical/button_state.h>
#include <ioj/input/physical/physical_key.h>
#include <ioj/levels/collision_grid_geometry.h>
#include <ioj/levels/control_context.h>
#include <ioj/menu/main_menu.h>
#include <ioj/menu/menu_destination.h>
#include <ioj/sim/entities/entity_type.h>
#include <ioj/sim/entities/health_type.h>
#include <ioj/sim/entities/ship_health.h>
#include <ioj/sim/levels/level_result.h>
#include <ioj/sim/levels/level_sim_init_data.h>
#include <ioj/vector.h>

#include <gtest/gtest.h>
#include <imgui.h>

#include <algorithm>
#include <memory_resource>
#include <optional>
#include <utility>

namespace ioj::tests {
namespace {
auto has_textured_triangle(ImDrawList const* list) -> bool {
    for (auto const& command : list->CmdBuffer) {
        auto const* vertices{list->VtxBuffer.Data + command.VtxOffset};
        auto const* indices{list->IdxBuffer.Data + command.IdxOffset};
        auto const count{command.ElemCount};
        for (unsigned i{}; i < count; i += 3) {
            auto const a{vertices[indices[i]].uv};
            auto const b{vertices[indices[i + 1]].uv};
            if (a.x != b.x || a.y != b.y) {
                return true;
            }
        }
    }
    return false;
}

class HeadlessMenuUi : public ::testing::Test {
  protected:
    void SetUp() override { ASSERT_TRUE(ImGui::GetIO().Fonts->Build()); }

    MenuUi ui_;
};
}

TEST_F(HeadlessMenuUi, MainAndPauseHaveTexturedGeometry) {
    PhysicalInputBatch const events;
    ApplicationQueue work;
    for (auto const screen : {MenuScreen::Main, MenuScreen::Pause}) {
        auto const* frame{ui_.draw(screen, {1280, 720}, events, 1.f, work).draw_data};
        ASSERT_NE(frame, nullptr);
        ASSERT_GT(frame->TotalIdxCount, 0);
        EXPECT_TRUE(std::ranges::any_of(frame->CmdLists, has_textured_triangle));
    }
}

TEST_F(HeadlessMenuUi, ButtonPressSignalsOnceAndReleaseQueuesNavigation) {
    PhysicalInputBatch events;
    ApplicationQueue work;
    auto const draw = [&] {
        auto const frame{ui_.draw(MenuScreen::Main, {1280, 720}, events, 1.f, work)};
        events.clear();
        return frame.event;
    };

    Vector2f const select_level{60.f, 16.f};
    events.motion(select_level, {});
    EXPECT_EQ(draw(), MenuUiEvent::None);

    events.pointer_button(select_level, PhysicalKey::LeftMouseButton, ButtonState::Pressed, 1);
    EXPECT_EQ(draw(), MenuUiEvent::ButtonPressed);
    EXPECT_EQ(draw(), MenuUiEvent::None);
    EXPECT_TRUE(work.order.empty());

    events.pointer_button(select_level, PhysicalKey::LeftMouseButton, ButtonState::Released, 1);
    EXPECT_EQ(draw(), MenuUiEvent::None);
    ASSERT_EQ(work.order.size(), 1u);
    ASSERT_EQ(work.order.front().kind(), LoopControl::Navigate);
    EXPECT_EQ(work.order.front().navigate(), MenuDestination::make_page(MainMenuItem::SelectLevel));
}

TEST_F(HeadlessMenuUi, GameplayHudRequiresLivePlayerControl) {
    sim::LevelSimInitData data{};
    data.collision.grid_spec = sim::ValidCollisionGridSpec{{{4, 4, 4}, {1000.f, 1000.f, 1000.f}}};
    for (auto type : EnumTraits<sim::EntityType>::values) {
        data.collision.entity_bounds.set_half_extents(type, {{10.f, 10.f, 10.f}});
    }

    auto& player{data.player.emplace()};
    player.config.cruise_speed = NonNegativeFinite<float>{0.f};
    player.health = sim::ShipHealth{sim::Health{1}};
    data.mine_positions = {{0, 0, 0}};
    std::optional<sim::LevelResult> result;
    ActiveLevel level{*std::pmr::new_delete_resource(), {}, std::move(data), result};
    level.follow_player();

    PhysicalInputBatch const events;
    ApplicationQueue work;
    auto const draw = [&] {
        return ui_.draw(MenuScreen::Closed, window_size, events, 1.f, work, &level).draw_data;
    };
    ASSERT_GT(draw()->TotalIdxCount, 0);
    level.options.control_context = levels::ControlContext::Observer;
    EXPECT_EQ(draw()->TotalIdxCount, 0);

    level.options.control_context = levels::ControlContext::Player;
    level.simulation.start();
    level.simulation.advance(level.simulation.clock().tick_period());
    ASSERT_TRUE(level.simulation.entity_tables().ids(sim::EntityType::PlayerShip).empty());
    EXPECT_EQ(draw()->TotalIdxCount, 0);
}

TEST_F(HeadlessMenuUi, ClosingClearsPreviousFrame) {
    PhysicalInputBatch const events;
    ApplicationQueue work;
    constexpr WindowSize size{1280, 720};
    auto const* pause{ui_.draw(MenuScreen::Pause, size, events, 1.f, work).draw_data};
    ASSERT_NE(pause, nullptr);
    ASSERT_GT(pause->TotalIdxCount, 0);

    for (auto const screen : {MenuScreen::Closed, MenuScreen::Completion}) {
        auto const* frame{ui_.draw(screen, size, events, 1.f, work).draw_data};
        ASSERT_NE(frame, nullptr);
        EXPECT_EQ(frame->TotalIdxCount, 0);
    }
}
}
