#pragma once

#include <lispb/diagnostic_kind.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace lispb {

class DiagnosticReader {
    friend class Diagnostics;

  public:
    explicit DiagnosticReader(Diagnostics const& diagnostics)
        : diagnostics_{diagnostics} {}
    template <DiagnosticKind kind>
        requires (kind != DiagnosticKind::Success)
    void read(auto&& consume) {
        assert(diagnostics_.kind(DiagnosticId{position_}) == kind);
        ++position_;
        extract(diagnostic_detail::signature<kind>(), consume);
    }

    void finish() const;
    auto next_message() -> std::string;

  private:
    template <typename T>
    auto take() -> T {
        auto const& values{Diagnostics::stream<T>(diagnostics_)};
        auto& cursor{Diagnostics::stream<T>(*this)};
        assert(cursor < values.size());

        return values[cursor++];
    }

    template <typename... T>
    void extract(diagnostic_detail::Signature<T...>, auto& consume) {
        extract_indices<T...>(consume, std::index_sequence_for<T...>{});
    }

    template <std::size_t index, typename T>
    struct Argument {
        T value;
    };

    template <typename... Args>
    struct Arguments : Args... {};
    template <typename... T, std::size_t... indices>
    void extract_indices(auto& consume, std::index_sequence<indices...>) {
        if constexpr (sizeof...(T) == 0) {
            consume();
        } else {
            Arguments<Argument<indices, T>...> arguments{};
            template for (constexpr auto i : {indices...}) {
                using Type = T...[i];
                static_cast<Argument<i, Type>&>(arguments).value = take<Type>();
            }

            consume(static_cast<Argument<indices, T>&>(arguments).value...);
        }
    }

    Diagnostics const& diagnostics_;
    std::uint32_t position_{};

    std::uint32_t strings_{};
    std::uint32_t keywords_{};
    std::uint32_t int32s_{};
    std::uint32_t uint32s_{};
    std::uint32_t uint64s_{};
    std::uint32_t floats_{};
    std::uint32_t doubles_{};
    std::uint32_t magnitudes_{};
    std::uint32_t characters_{};
};

}
