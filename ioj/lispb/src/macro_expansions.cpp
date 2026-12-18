#include <lispb/syntax/macro_expansions.h>

#include <lispb/strings.h>
#include <lispb/syntax/source_location.h>
#include <lispb/syntax/sources.h>

#include <cstdint>
#include <format>
#include <iterator>

namespace lispb {

auto MacroExpansions::add(StringId const name,
                          SourceSpan const invocation,
                          SourceSpan const definition) -> ExpansionId {
    auto const id{ExpansionId{static_cast<std::uint32_t>(names_.size())}};
    names_.push_back(name);
    invocations_.push_back(invocation);
    definitions_.push_back(definition);

    return id;
}

auto MacroExpansions::text(Sources const& sources, ExpansionId const expansion) const
    -> std::string {
    std::string result;
    auto const& strings{sources.strings()};

    for (auto id{expansion}; id.value != 0; id = invocations_[id.value].expansion) {
        std::format_to(std::back_inserter(result),
                       "\n  macro '{}' defined at {}\n  expanded at {}",
                       strings.view(names_[id.value]),
                       format_location(sources, definitions_[id.value]),
                       format_location(sources, invocations_[id.value]));
    }

    return result;
}

void MacroExpansions::clear() {
    names_.resize(1);
    invocations_.resize(1);
    definitions_.resize(1);
}

}
