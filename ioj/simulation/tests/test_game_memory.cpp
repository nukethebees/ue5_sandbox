#include "support/simulation_test_support.h"
#include <ioj/memory/bump_resource.h>
#include <ioj/sim/memory/game_memory.h>

#include <memory_resource>

namespace ioj::sim::tests {

TEST(IojSimulation, GameMemoryTest) {
    memory::BumpResource backing{512, *std::pmr::new_delete_resource()};
    GameMemory memory{backing};
    {
        auto* const local{memory.allocate(128, 64)};
        auto* const overflow{memory.allocate(1024, 256)};

        memory.deallocate(overflow, 1024, 256);
        memory.deallocate(local, 128, 64);
    }

    backing.reset();
    EXPECT_EQ(backing.used_bytes(), 0u);

    GameMemory failing{*std::pmr::null_memory_resource()};
    EXPECT_THROW((void)failing.allocate(32, 8), std::bad_alloc);
}
}
