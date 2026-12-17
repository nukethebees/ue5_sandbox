#pragma once

#include <lispb/indices.h>

#include <optional>

namespace lispb {
class Strings;

struct ReferenceName {
    StringId spelling;
};

auto recognize_reference(Strings& strings, StringId text) -> std::optional<ReferenceName>;
}
