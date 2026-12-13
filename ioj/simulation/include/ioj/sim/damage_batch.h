#pragma once

#include <ioj/sim/direct_damage_events.h>
#include <ioj/sim/index_span.h>

#include <span>

namespace ioj::sim {
struct DamageBatch {
    DirectDamageEvents::CompactConstView events;
    std::span<IndexSpan const> recipients;
};
}
