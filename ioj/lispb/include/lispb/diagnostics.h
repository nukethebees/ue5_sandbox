#pragma once
#include <ioj/require.h>

#include <lispb/diagnostic_kind.h>
#include <lispb/error_or.h>
#include <lispb/language_keyword.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax/source_span.h>

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace lispb {
class Sources;
namespace diagnostic_detail {
template <typename... T>
struct Signature {};
#define LISPB_DIAGNOSTIC_SIGNATURES(X)                                                         \
    X(diagnostic_magnitude_keyword, SignedMagnitude, LanguageKeyword)                          \
    X(diagnostic_float_keyword, float, LanguageKeyword)                                        \
    X(diagnostic_double_keyword, double, LanguageKeyword)                                      \
    X(diagnostic_string_float, StringId, float)                                                \
    X(diagnostic_string_double, StringId, double)                                              \
    X(diagnostic_string, StringId)                                                             \
    X(diagnostic_string_string, StringId, StringId)                                            \
    X(diagnostic_string_string_string, StringId, StringId, StringId)                           \
    X(diagnostic_no_arguments)                                                                 \
    X(diagnostic_string_int32_int32_int32, StringId, std::int32_t, std::int32_t, std::int32_t) \
    X(diagnostic_string_uint64, StringId, std::uint64_t)                                       \
    X(diagnostic_keyword_string, LanguageKeyword, StringId)                                    \
    X(diagnostic_keyword, LanguageKeyword)                                                     \
    X(diagnostic_string_uint32_uint32, StringId, std::uint32_t, std::uint32_t)                 \
    X(diagnostic_string_string_uint64, StringId, StringId, std::uint64_t)                      \
    X(diagnostic_string_magnitude, StringId, SignedMagnitude)                                  \
    X(diagnostic_string_keyword, StringId, LanguageKeyword)                                    \
    X(diagnostic_int32_int32, std::int32_t, std::int32_t)                                      \
    X(diagnostic_keyword_int32_uint64, LanguageKeyword, std::int32_t, std::uint64_t)           \
    X(diagnostic_double_double, double, double)                                                \
    X(diagnostic_float_float, float, float)                                                    \
    X(diagnostic_magnitude, SignedMagnitude)                                                   \
    X(diagnostic_uint64_uint64, std::uint64_t, std::uint64_t)                                  \
    X(diagnostic_keyword_uint64_uint64, LanguageKeyword, std::uint64_t, std::uint64_t)         \
    X(diagnostic_uint64, std::uint64_t)                                                        \
    X(diagnostic_keyword_uint64, LanguageKeyword, std::uint64_t)                               \
    X(diagnostic_char, char)
template <DiagnosticKind kind>
consteval auto signature() {
#define LISPB_MATCH(group, ...) \
    +int {                      \
        is_##group(kind)        \
    }
    static_assert(0 LISPB_DIAGNOSTIC_SIGNATURES(LISPB_MATCH) == 1);
#undef LISPB_MATCH
#define LISPB_SELECT(group, ...)         \
    if constexpr (is_##group(kind)) {    \
        return Signature<__VA_ARGS__>{}; \
    }
    LISPB_DIAGNOSTIC_SIGNATURES(LISPB_SELECT)
#undef LISPB_SELECT
}
#undef LISPB_DIAGNOSTIC_SIGNATURES

}
class DiagnosticReader;
class Diagnostics {
  public:
    explicit Diagnostics(Strings& store)
        : store_{store} {}
    template <DiagnosticKind kind, typename... Args>
        requires (kind != DiagnosticKind::success)
    auto add(SourceSpan span, Args const&... args) -> FailureId {
        return record<kind>(span, {}, diagnostic_detail::signature<kind>(), args...);
    }
    template <DiagnosticKind kind, typename... Args>
        requires (kind != DiagnosticKind::success)
    auto add_context(SourceSpan span, FailureId cause, Args const&... args) -> FailureId {
        return record<kind>(span, cause.get(), diagnostic_detail::signature<kind>(), args...);
    }
    auto size() const -> std::size_t { return kinds_.size(); }
    auto kind(DiagnosticId id) const -> DiagnosticKind { return kinds_[index(id)]; }
    auto span(DiagnosticId id) const -> SourceSpan { return spans_[index(id)]; }
    auto cause(DiagnosticId id) const -> DiagnosticId { return causes_[index(id)]; }
    void relocate(DiagnosticId id, SourceFileId file, std::uint32_t offset) {
        auto& location{spans_[index(id)]};
        location.file = file;
        location.offset += offset;
        location.end_offset += offset;
    }
    void set_expansion(DiagnosticId id, ExpansionId expansion) {
        spans_[index(id)].expansion = expansion;
    }
    auto message(DiagnosticId id) const -> std::string;
    auto render(Sources const& sources, MacroExpansions const& expansions) const
        -> std::vector<std::string>;
    void clear();
  private:
    friend class DiagnosticReader;
    auto index(DiagnosticId id) const -> std::size_t;
    auto append(DiagnosticKind kind, SourceSpan span, DiagnosticId cause) -> FailureId;
    auto intern(std::string_view text) -> StringId;
    template <typename T, typename Self>
    static auto& stream(Self& self) {
        if constexpr (std::same_as<T, StringId>) {
            return self.strings_;
        } else if constexpr (std::same_as<T, LanguageKeyword>) {
            return self.keywords_;
        } else if constexpr (std::same_as<T, std::int32_t>) {
            return self.int32s_;
        } else if constexpr (std::same_as<T, std::uint32_t>) {
            return self.uint32s_;
        } else if constexpr (std::same_as<T, std::uint64_t>) {
            return self.uint64s_;
        } else if constexpr (std::same_as<T, float>) {
            return self.floats_;
        } else if constexpr (std::same_as<T, double>) {
            return self.doubles_;
        } else if constexpr (std::same_as<T, SignedMagnitude>) {
            return self.magnitudes_;
        } else if constexpr (std::same_as<T, char>) {
            return self.characters_;
        }
    }
    template <typename T, typename Arg>
    static auto prepare(Arg const& arg) {
        if constexpr (std::same_as<T, StringId> && !std::same_as<Arg, StringId>) {
            return std::string{arg};
        } else {
            return arg;
        }
    }
    template <typename T, typename Arg>
    void push(Arg const& arg) {
        auto& values{stream<T>(*this)};
        if constexpr (std::same_as<T, StringId> && !std::same_as<Arg, StringId>) {
            values.push_back(intern(arg));
        } else {
            values.push_back(T{arg});
        }
    }
    template <DiagnosticKind kind, typename... T, typename... Args>
    auto record(SourceSpan span,
                DiagnosticId cause,
                diagnostic_detail::Signature<T...>,
                Args const&... args) -> FailureId {
        static_assert(sizeof...(T) == sizeof...(Args));
        // Stabilize text views before interning can grow the same character buffer.
        auto store_arguments = [&](auto const&... values) { (push<T>(values), ...); };
        store_arguments(prepare<T>(args)...);
        return append(kind, span, cause);
    }
    Strings& store_;
    std::vector<DiagnosticKind> kinds_;
    std::vector<SourceSpan> spans_;
    std::vector<DiagnosticId> causes_;
    std::vector<StringId> strings_;
    std::vector<LanguageKeyword> keywords_;
    std::vector<std::int32_t> int32s_;
    std::vector<std::uint32_t> uint32s_;
    std::vector<std::uint64_t> uint64s_;
    std::vector<float> floats_;
    std::vector<double> doubles_;
    std::vector<SignedMagnitude> magnitudes_;
    std::vector<char> characters_;
};
class DiagnosticReader {
    friend class Diagnostics;
  public:
    explicit DiagnosticReader(Diagnostics const& diagnostics)
        : diagnostics_{diagnostics} {}
    template <DiagnosticKind kind>
        requires (kind != DiagnosticKind::success)
    void read(auto&& consume) {
        ioj::require(diagnostics_.kind(DiagnosticId{++position_}) == kind,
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
