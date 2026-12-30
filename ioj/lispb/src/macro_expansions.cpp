#include <lispb/macro_expansions.h>

#include <ioj/string_encoding.h>
#include <ioj/strings.h>

#include <lispb/source_location.h>
#include <lispb/sources.h>

#include <cassert>
#include <cstdint>
#include <format>
#include <iterator>
#include <limits>

namespace lispb {

auto MacroExpansions::add(StringId const name,
                          SourceSpan const invocation,
                          SourceSpan const definition) -> ExpansionId {
    assert(names_.size() < std::numeric_limits<std::uint32_t>::max());
    auto const id{ExpansionId{static_cast<std::uint32_t>(names_.size())}};
    names_.push_back(name);
    invocations_.push_back(invocation);
    definitions_.push_back(definition);

    return id;
}

auto MacroExpansions::text(ioj::Strings const& strings,
                           Sources const& sources,
                           ExpansionId const expansion) const -> std::string {
    std::string result;

    for (auto id{expansion}; id != ExpansionId{}; id = invocations_[id.value].expansion) {
        ioj::StringDecodeBuffer buffer;
        std::format_to(std::back_inserter(result),
                       "\n  macro '{}' defined at {}\n  expanded at {}",
                       strings.view(names_[id.value], buffer),
                       format_location(sources, definitions_[id.value]),
                       format_location(sources, invocations_[id.value]));
    }

    return result;
}

void MacroExpansions::clear() {
    names_.clear();
    invocations_.clear();
    definitions_.clear();
}

}
