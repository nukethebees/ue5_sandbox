#include <ioj/index_span.h>
#include <ioj/string_encoding.h>
#include <ioj/string_storage.h>
#include <ioj/strings.h>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace ioj {
namespace {
using namespace std::string_view_literals;

static_assert(sizeof(StringId) == 4);
static_assert(std::is_nothrow_default_constructible_v<Strings>);
static_assert(std::is_nothrow_destructible_v<Strings>);
static_assert(noexcept(std::declval<Strings&>().intern({})));
static_assert(noexcept(std::declval<Strings&>().slice({}, {})));
static_assert(noexcept(std::declval<Strings const&>().view({},
                                                           std::declval<StringDecodeBuffer&>())));

constexpr auto round_trips(std::string_view text) -> bool {
    StringDecodeBuffer buffer{};
    auto const id{try_encode_embedded(text)};
    return id && detail::decode_embedded(*id, buffer) == text;
}

static_assert(try_encode_embedded("") == StringId{});
static_assert(round_trips("") && round_trips("\xff\0"sv) && round_trips("a\0b\0"sv));
static_assert(round_trips("aZ9-_") && round_trips("aaaaa"));
static_assert(!try_encode_embedded("abc\x80") && !try_encode_embedded("four!") &&
              !try_encode_embedded("abcdef"));

auto check_intern(Strings& strings, std::string_view text) -> StringId {
    StringDecodeBuffer buffer;
    auto const id{strings.intern(text)};
    EXPECT_EQ(strings.view(id, buffer), text);
    EXPECT_EQ(strings.intern(text), id);
    return id;
}

TEST(Strings, EmbeddedBoundariesAndIndependentBuffers) {
    Strings strings;
    for (auto const text :
         {""sv, "\0"sv, "\xff"sv, "a\0"sv, "\x80\xff\0"sv, "\0\0\0\0"sv, "abc\x7f"sv, "aaaaa"sv}) {
        EXPECT_EQ(try_encode_embedded(text), check_intern(strings, text));
    }

    for (auto const text : {"abc\x80"sv, "four!"sv, "abc\0d"sv, "123456"sv}) {
        EXPECT_FALSE(try_encode_embedded(text));
        EXPECT_EQ(check_intern(strings, text).kind(), StringIdKind::External);
    }

    for (auto const c : "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_"sv) {
        std::string const text(5, c);
        EXPECT_EQ(check_intern(strings, text).kind(), StringIdKind::Identifier);
    }

    StringDecodeBuffer first;
    StringDecodeBuffer second;
    auto const left{strings.view(strings.intern("Alpha"), first)};
    auto const right{strings.view(strings.intern("beta"), second)};
    EXPECT_EQ(left, "Alpha");
    EXPECT_EQ(right, "beta");
}

TEST(Strings, CommonIdsHaveTheSameExternalPrefixInEveryRepository) {
    Strings first;
    Strings second;
    auto const check{[&](StringId id, std::uint32_t index, std::string_view text) {
        EXPECT_EQ(id.kind(), StringIdKind::External);
        EXPECT_EQ(id.payload(), index);
        for (auto const* strings : {&first, &second}) {
            StringDecodeBuffer buffer;
            EXPECT_EQ(strings->view(id, buffer), text);
        }
        EXPECT_EQ(first.intern(text), id);
        EXPECT_EQ(second.intern(text), id);
    }};

    check(common_string_ids::packed_record, 1, "packed-record");
    check(common_string_ids::tagged_union, 2, "tagged-union");
    check(common_string_ids::integer_scalar, 3, "integer-scalar");
    check(common_string_ids::export_cpp, 4, "export-cpp");
}

TEST(StringStorage, TerminatedTextAndViewsSurviveGrowth) {
    StringStorage storage;
    auto const plain{storage.append("plain")};
    auto const text{storage.append_terminated("value")};
    auto const empty{storage.append_terminated({})};
    EXPECT_EQ(text.offset, plain.end());
    EXPECT_EQ(text.count, 5U);
    EXPECT_EQ(empty.offset, text.end() + 1U);
    EXPECT_TRUE(empty.is_empty());

    auto const view{storage.view(plain)};
    auto const value{storage.c_str(text)};
    auto const zero{storage.c_str(empty)};
    auto const large{storage.append(std::string(128 * 1024, 'x'))};

    EXPECT_EQ(large.offset, empty.offset + 1U);
    EXPECT_EQ(storage.view(plain).data(), view.data());
    EXPECT_EQ(view, "plain");
    EXPECT_EQ(storage.view(text), "value");
    EXPECT_EQ(storage.c_str(text), value);
    EXPECT_EQ(storage.c_str(empty), zero);
    EXPECT_EQ(value[text.count], '\0');
    EXPECT_EQ(*zero, '\0');
}

TEST(Strings, EmbeddedNullsArePartOfTheInternedValue) {
    Strings strings;
    StringDecodeBuffer buffer;
    auto const text{std::string_view{"a\0b", 3}};
    auto const id{strings.intern(text)};
    EXPECT_EQ(strings.intern(text), id);
    EXPECT_NE(strings.intern("a"), id);
    EXPECT_EQ(strings.view(id, buffer), text);
}

TEST(Strings, RetainsViewsAndSliceIdentityAcrossGrowth) {
    Strings strings;
    StringDecodeBuffer buffer;
    auto const source{strings.intern("prefix.long-value.suffix")};
    auto const parent{strings.view(source, buffer)};
    auto const part{strings.slice(source, IndexSpan::from_half_open(7, 17))};
    auto const view{strings.view(part, buffer)};
    ASSERT_EQ(view.data(), parent.data() + 7);
    EXPECT_EQ(strings.intern("long-value"), part);
    auto const nested_long{strings.slice(part, {2, 8})};
    EXPECT_EQ(strings.view(nested_long, buffer).data(), parent.data() + 9);
    EXPECT_EQ(strings.intern("ng-value"), nested_long);

    std::string const large_text(128 * 1024, 'x');
    auto const large{strings.intern(large_text)};
    EXPECT_EQ(strings.view(large, buffer), large_text);

    ASSERT_EQ(strings.view(part, buffer).data(), view.data());
    EXPECT_EQ(view, "long-value");
    EXPECT_EQ(strings.slice(source, {7, 10}), part);
}

TEST(Strings, SlicesShareCanonicalIdsWithDirectInterning) {
    Strings strings;
    StringDecodeBuffer buffer;
    auto const source{strings.intern("prefix.value.suffix")};
    auto const part{strings.slice(source, IndexSpan::from_half_open(7, 12))};
    EXPECT_EQ(strings.view(part, buffer), "value");
    EXPECT_EQ(strings.intern("value"), part);

    auto const nested{strings.slice(part, IndexSpan::from_half_open(1, 4))};
    EXPECT_EQ(strings.intern("alu"), nested);
    EXPECT_EQ(strings.slice(part, {0, 5}), part);
    EXPECT_EQ(strings.slice(part, {5, 0}), StringId{});
    EXPECT_EQ(strings.slice(source, {19, 0}), StringId{});
    EXPECT_EQ(strings.slice({}, {}), StringId{});

    auto const prefix{strings.intern("prefix")};
    EXPECT_EQ(strings.slice(source, {0, 6}), prefix);
    EXPECT_EQ(strings.slice(source, {0, 19}), source);
}

TEST(Strings, EndpointClassesAndRetainedBytesPreserveExactIdentity) {
    Strings strings;
    for (auto const first : "aAzZ!09\x80"sv) {
        for (auto const last : "zZaA?18\xff"sv) {
            std::string text{"x.same.x"};
            text.front() = first;
            text.back() = last;
            check_intern(strings, text);
        }
    }

    for (auto const width : {2u, 3u, 4u, 5u, 8u, 9u, 16u, 17u}) {
        std::string text(width + 2, 'x');
        text[1] = '\x80';
        auto const id{check_intern(strings, text)};
        EXPECT_EQ(id.kind(), StringIdKind::External);
        for (std::size_t i{1}; i <= width; ++i) {
            auto changed{text};
            changed[i] ^= 1;
            EXPECT_NE(check_intern(strings, changed), id);
        }
    }
}

TEST(Strings, WideKeysRequireAllLanesOfOneCandidate) {
    Strings strings;
    std::string const query(18, 'x');
    auto left{query};
    auto right{query};
    left[1] = 'a';
    right[9] = 'b';
    auto const first{check_intern(strings, left)};
    auto const second{check_intern(strings, right)};
    auto const match{check_intern(strings, query)};
    EXPECT_NE(match, first);
    EXPECT_NE(match, second);

    std::string const full(32, '!');
    auto const original{check_intern(strings, full)};
    for (std::size_t i{}; i < full.size(); ++i) {
        auto changed{full};
        changed[i] = '?';
        EXPECT_NE(check_intern(strings, changed), original);
    }
}

TEST(Strings, ZeroPaddingCannotMatchAnUnoccupiedSlot) {
    Strings strings;
    for (auto const length : {6u, 10u, 18u}) {
        std::string text(length, '\0');
        text.front() = 'a';
        text.back() = 'z';
        for (char counter{1}; counter <= 33; ++counter) {
            text[1] = counter;
            check_intern(strings, text);
        }

        text[1] = 0;
        check_intern(strings, text);
    }
}

TEST(Strings, BucketPagesAndOverflowPreserveEarlierIds) {
    Strings strings;
    auto const exercise{[&](std::string text, std::uint32_t count) {
        std::vector<StringId> ids;
        ids.reserve(count);
        auto const set_counter{[&](std::uint32_t i) {
            text[1] = static_cast<char>(i & 0xffu);
            text[2] = static_cast<char>(0x80u | (i >> 8));
        }};

        for (std::uint32_t i{}; i < count; ++i) {
            set_counter(i);
            ids.push_back(check_intern(strings, text));
        }

        for (std::uint32_t i{}; i < count; ++i) {
            set_counter(i);
            EXPECT_EQ(strings.intern(text), ids[i]) << i;
        }
    }};

    exercise(std::string(32, '!'), 1538);
    exercise("axxb", 2050);
}

TEST(Strings, LongStringsCompareAllBytes) {
    Strings strings;
    for (auto const length : {33u, 65u, 1024u}) {
        std::string text(length, 'a');
        auto const id{check_intern(strings, text)};
        text[length - 2] = 'b';
        EXPECT_NE(check_intern(strings, text), id);
    }
}

}
}
