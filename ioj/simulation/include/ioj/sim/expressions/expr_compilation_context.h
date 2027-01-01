#pragma once
#include <ioj/levels/identifiers.h>
#include <ioj/linear_map.h>
#include <ioj/memory/memory_resource.h>
#include <ioj/sim/expressions/timer_handle.h>
#include <ioj/sim/levels/level_entity_ref.h>

#include <span>
namespace ioj::sim {
struct ExprCompilationContext {
    LinearMap<levels::EntityId, LevelEntityRef> const& entities;
    std::span<TimerHandle const> timers;
    memory::MemoryResource& scratch{memory::new_delete_resource()};
};
}
