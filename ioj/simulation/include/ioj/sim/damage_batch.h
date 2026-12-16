#pragma once

#include <ioj/index_span.h>
#include <ioj/sim/direct_damage_events.h>

#include <span>

namespace ioj::sim {
struct DamageBatch {
    DirectDamageEvents::CompactConstView events;
    std::span<IndexSpan const> recipients;
};
}
