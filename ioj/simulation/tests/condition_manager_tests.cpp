#include <ioj/levels/logic_indices.h>
#include <ioj/levels/logic_payload_store.h>
#include <ioj/memory/memory_resource.h>
#include <ioj/sim/entities/entity_ledger.h>
#include <ioj/sim/entities/entity_tables.h>
#include <ioj/sim/expressions/condition_manager.h>
#include <ioj/sim/expressions/expr_compilation_context.h>
#include <ioj/sim/expressions/expr_evaluation_context.h>
#include <ioj/sim/expressions/timers.h>
#include <ioj/virtual_array.h>

#include <gtest/gtest.h>

#include <array>
#include <initializer_list>
#include <span>

namespace ioj::sim::expression_tests {
using namespace ioj::levels;

auto children(std::initializer_list<ExprIndex> indices) -> VirtualArray<ExprIndex> {
    VirtualArray<ExprIndex> result;
    result.push_back(std::span{indices});
    return result;
}

TEST(Expressions, BooleanOperatorsEvaluateSharedLeavesInDependencyOrder) {
    EntityLedger ledger;
    EntityTables tables{};
    auto& scratch{memory::new_delete_resource()};
    LogicPayloadStore payloads;
    std::array const nodes{
        payloads.add(AllExpr{children({1, 2})}),
        payloads.add(NotExpr{children({3})}),
        payloads.add(XorExpr{children({3, 4, 4})}),
        payloads.add(TimerElapsedExpr{0}),
        payloads.add(TimerElapsedExpr{1}),
        payloads.add(AnyExpr{children({3, 4})}),
        payloads.add(AllExpr{}),
        payloads.add(AnyExpr{}),
        payloads.add(XorExpr{}),
    };
    std::span<EntityId const> const no_entities{};
    for (auto const a : {false, true}) {
        for (auto const b : {false, true}) {
            Timers timers;
            std::array const timer_handles{timers.add(), timers.add()};
            if (a) {
                timers.start(timer_handles[0], 0);
            }
            if (b) {
                timers.start(timer_handles[1], 0);
            }
            timers.tick(1);

            ConditionManager expressions;
            std::array<ExprHandle, nodes.size()> handles;
            expressions.append(payloads, nodes, {{}, timer_handles}, handles);
            expressions.evaluate({ledger, timers, no_entities, tables, scratch});
            EXPECT_FALSE(expressions.result(handles[0]));
            EXPECT_EQ(expressions.result(handles[1]), !a);
            EXPECT_EQ(expressions.result(handles[2]), a);
            EXPECT_EQ(expressions.result(handles[5]), a || b);
            EXPECT_TRUE(expressions.result(handles[6]));
            EXPECT_FALSE(expressions.result(handles[7]));
            EXPECT_FALSE(expressions.result(handles[8]));
        }
    }
}

TEST(Expressions, LatchObservationsAndCompositesUseTheSameCycleSample) {
    EntityLedger ledger;
    EntityTables tables{};
    auto& scratch{memory::new_delete_resource()};
    Timers timers;
    ConditionManager expressions;
    LogicPayloadStore payloads;
    std::array const nodes{
        payloads.add(AllExpr{}),
        payloads.add(LatchedTrueExpr{0}),
        payloads.add(AllExpr{children({1})}),
        payloads.add(LatchedTrueExpr{1}),
        payloads.add(LatchedFalseExpr{0}),
    };
    std::array<ExprHandle, nodes.size()> handles;
    expressions.append(payloads, nodes, {{}, {}}, handles);

    expressions.add_latch({handles[0], handles[0]});
    expressions.add_latch({handles[2], handles[0]});
    ExprEvaluationContext const inputs{ledger, timers, {}, tables, scratch};
    for (int cycle{}; cycle < 3; ++cycle) {
        expressions.commit_latches();
        expressions.evaluate(inputs);
        EXPECT_EQ(expressions.result(handles[1]), cycle >= 1);
        EXPECT_EQ(expressions.result(handles[2]), cycle >= 1);
        EXPECT_EQ(expressions.result(handles[3]), cycle >= 2);
        EXPECT_FALSE(expressions.result(handles[4]));
    }
}

TEST(Expressions, SharedDagEvaluatesChildrenFirstWithoutRetiringSharedLeaves) {
    EntityLedger ledger;
    EntityTables tables{};
    auto& scratch{memory::new_delete_resource()};
    ConditionManager expressions;
    Timers timers;
    auto const first{timers.add()};
    auto const second{timers.add()};
    LogicPayloadStore payloads;
    std::array const nodes{payloads.add(AllExpr{children({1, 2})}),
                           payloads.add(AllExpr{children({3, 3, 4})}),
                           payloads.add(AnyExpr{children({3, 4})}),
                           payloads.add(TimerElapsedExpr{0}),
                           payloads.add(TimerElapsedExpr{1})};
    std::array const timer_handles{first, second};
    std::array<ExprHandle, nodes.size()> handles;
    expressions.append(payloads, nodes, {{}, timer_handles}, handles);

    timers.start(first, 10);
    timers.start(second, 20);

    timers.tick(10);
    expressions.evaluate({ledger, timers, {}, tables, scratch});
    EXPECT_EQ(expressions.result(handles[2]), true);
    EXPECT_EQ(expressions.result(handles[4]), false);
    EXPECT_EQ(expressions.result(handles[0]), false);

    timers.tick(10);
    expressions.evaluate({ledger, timers, {}, tables, scratch});
    EXPECT_EQ(expressions.result(handles[0]), true);
}

TEST(Expressions, StoppedTimersAndStartAreVisibleOnNextEvaluation) {
    EntityLedger ledger;
    EntityTables tables{};
    auto& scratch{memory::new_delete_resource()};
    ConditionManager expressions;
    Timers timers;
    auto const first{timers.add()};
    auto const second{timers.add()};
    auto const zero{expressions.add_timer_elapsed(first)};
    auto const delayed{expressions.add_timer_elapsed(second)};
    timers.tick(100);
    expressions.evaluate({ledger, timers, {}, tables, scratch});
    EXPECT_EQ(expressions.result(zero), false);
    EXPECT_EQ(expressions.result(delayed), false);

    timers.start(first, 0);
    timers.start(second, 3);
    EXPECT_EQ(expressions.result(zero), false);
    timers.tick(1);
    EXPECT_EQ(expressions.result(zero), false);
    expressions.evaluate({ledger, timers, {}, tables, scratch});
    EXPECT_EQ(expressions.result(zero), true);
    EXPECT_EQ(expressions.result(delayed), false);
    timers.tick(1);
    expressions.evaluate({ledger, timers, {}, tables, scratch});
    EXPECT_EQ(expressions.result(delayed), false);
    timers.tick(1);
    expressions.evaluate({ledger, timers, {}, tables, scratch});
    EXPECT_EQ(expressions.result(delayed), true);
}

}
