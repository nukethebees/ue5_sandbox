#pragma once

#include <ioj/require.h>

#include <lispb/diagnostic_kind.h>
#include <lispb/diagnostics.h>
#include <lispb/indices.h>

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
        requires (kind != DiagnosticKind::success)
    void read(auto&& consume) {
        ioj::require(diagnostics_.kind(DiagnosticId{position_++}) == kind,
                     "Unexpected diagnostic kind");
        extract(diagnostic_detail::signature<kind>(), consume);
    }

    void finish() const;
    auto next_message() -> std::string;

  private:
    template <typename T>
    auto take() -> T {
        auto const& values{Diagnostics::stream<T>(diagnostics_)};
        auto& cursor{Diagnostics::stream<T>(*this)};
        ioj::require(cursor < values.size(), "Missing diagnostic payload");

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

    std::size_t strings_{};
    std::size_t keywords_{};
    std::size_t int32s_{};
    std::size_t uint32s_{};
    std::size_t uint64s_{};
    std::size_t floats_{};
    std::size_t doubles_{};
    std::size_t magnitudes_{};
    std::size_t characters_{};
};

}
