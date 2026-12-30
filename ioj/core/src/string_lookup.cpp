#include <ioj/string_lookup.h>

#include <ioj/constrained_numbers.h>
#include <ioj/linear_search.h>
#include <ioj/memory/virtual_region.h>
#include <ioj/string_encoding.h>
#include <ioj/strings.h>

#include <hwy/highway.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <memory>
#include <string_view>
#include <utility>

HWY_BEFORE_NAMESPACE();
namespace ioj::string_lookup {
namespace hn = hwy::HWY_NAMESPACE;

inline constexpr std::uint32_t max_bucket_length{32};
inline constexpr std::uint32_t endpoint_bits{6};
inline constexpr std::uint32_t endpoint_count{1u << endpoint_bits};
inline constexpr std::uint32_t other_endpoint{52};
inline constexpr std::uint32_t bucket_count{max_bucket_length * endpoint_count * endpoint_count};

inline constexpr std::size_t bucket_bytes{64 * 1024};
inline constexpr auto reservation_bytes{bucket_count * bucket_bytes};
inline constexpr std::size_t key_bytes{48 * 1024};
inline constexpr std::size_t id_bytes{bucket_bytes - key_bytes};
inline constexpr auto ids_per_page{memory::os_page_size / sizeof(StringId)};
static_assert(reservation_bytes == (std::size_t{8} << 30));
static_assert(memory::os_page_size == 4096 && bucket_bytes % memory::os_page_size == 0);
static_assert(key_bytes % memory::os_page_size == 0 && ids_per_page == 1024);
static_assert(memory::os_page_size % alignof(StringId) == 0);

constexpr auto capacity(std::size_t width) noexcept -> std::size_t {
    auto const limit{std::min(key_bytes / width, id_bytes / sizeof(StringId))};
    return limit - limit % detail::linear_block_size;
}
static_assert(capacity(2) == 4096 && capacity(4) == 4096 && capacity(8) == 4096);
static_assert(capacity(16) == 3072 && capacity(32) == 1536);

auto endpoint(char byte) noexcept -> std::uint32_t {
    return std::min(detail::identifier_code(static_cast<unsigned char>(byte)), other_endpoint);
}

template <typename Lane, std::size_t N = 1>
auto pack(std::string_view text) noexcept -> std::array<Lane, N> {
    static_assert(sizeof(std::array<Lane, N>) == N * sizeof(Lane));
    static_assert(memory::os_page_size % alignof(Lane) == 0);
    static_assert(memory::os_page_size % (detail::linear_block_size * N * sizeof(Lane)) == 0);
    assert(text.size() <= N * sizeof(Lane));

    std::array<Lane, N> key{};
    std::memcpy(key.data(), text.data(), text.size());
    return key;
}

auto with_bucket(std::string_view text, auto visit) noexcept {
    // All strings shorter than four bytes embed.
    assert(text.size() >= 4 && text.size() <= max_bucket_length);
    auto const length{static_cast<std::uint32_t>(text.size())};
    auto const first{endpoint(text.front())};
    auto const last{endpoint(text.back())};
    auto const index{((length - 1) << (2 * endpoint_bits)) | (first << endpoint_bits) | last};

    if (first < other_endpoint) {
        text.remove_prefix(1);
    }
    if (last < other_endpoint) {
        text.remove_suffix(1);
    }

    if (text.size() <= 2) {
        return visit(index, pack<std::uint16_t>(text));
    }
    if (text.size() <= 4) {
        return visit(index, pack<std::uint32_t>(text));
    }
    if (text.size() <= 8) {
        return visit(index, pack<std::uint64_t>(text));
    }
    if (text.size() <= 16) {
        return visit(index, pack<std::uint64_t, 2>(text));
    }
    return visit(index, pack<std::uint64_t, 4>(text));
}

template <typename Lane>
auto search(Lane const* keys, std::size_t count, std::array<Lane, 1> const& key) noexcept
    -> std::size_t {
    constexpr std::size_t lanes{32 / sizeof(Lane)};
    static_assert(detail::linear_block_size % lanes == 0);
    constexpr hn::FixedTag<Lane, lanes> d{};
    auto const needle{hn::Set(d, key[0])};

    for (std::size_t i{}; i < count; i += lanes) {
        auto const matches{hn::Eq(needle, hn::LoadU(d, keys + i))};
        auto const lane{hn::FindFirstTrue(d, matches)};
        if (lane >= 0) {
            auto const index{i + static_cast<std::size_t>(lane)};
            return index < count ? index : count;
        }
    }

    return count;
}

static auto search(std::uint64_t const* keys,
                   std::size_t count,
                   std::array<std::uint64_t, 2> const& key) noexcept -> std::size_t {
    constexpr hn::FixedTag<std::uint64_t, 4> d{};
    auto const needle{hn::LoadDup128(d, key.data())};
    for (std::size_t i{}; i < count; i += 2) {
        auto const matches{hn::Eq(needle, hn::LoadU(d, keys + 2 * i))};
        std::array<std::uint8_t, 8> mask_bytes{};
        hn::StoreMaskBits(d, matches, mask_bytes.data());
        auto const mask{mask_bytes[0]};
        auto const pairs{mask & (mask >> 1) & 5};
        if (pairs != 0) {
            // A match in the last padded lane pair returns count.
            return (pairs & 1) != 0 ? i : i + 1;
        }
    }

    return count;
}

static auto search(std::uint64_t const* keys,
                   std::size_t count,
                   std::array<std::uint64_t, 4> const& key) noexcept -> std::size_t {
    constexpr hn::FixedTag<std::uint64_t, 4> d{};
    auto const needle{hn::LoadU(d, key.data())};
    for (std::size_t i{}; i < count; ++i) {
        if (hn::AllTrue(d, hn::Eq(needle, hn::LoadU(d, keys + 4 * i)))) {
            return i;
        }
    }

    return count;
}

template <typename Lane, std::size_t N>
void append(std::byte* bucket,
            std::uint32_t count,
            std::array<Lane, N> const& key,
            StringId id) noexcept {
    auto* const position{bucket + count * N * sizeof(Lane)};
    auto* const lanes{reinterpret_cast<Lane*>(position)};
    if (count % detail::linear_block_size == 0) {
        if (count * N * sizeof(Lane) % memory::os_page_size == 0) {
            memory::commit_bytes_4k(position, memory::os_page_size);
        }

        std::uninitialized_value_construct_n(lanes, detail::linear_block_size * N);
    }

    auto* const destination{bucket + key_bytes + count * sizeof(StringId)};
    if (count % ids_per_page == 0) {
        memory::commit_bytes_4k(destination, memory::os_page_size);
    }

    std::copy_n(key.data(), N, lanes);
    std::construct_at(reinterpret_cast<StringId*>(destination), id);
}
}
HWY_AFTER_NAMESPACE();

namespace ioj {
StringLookup::StringLookup() noexcept
    : buckets_{memory::reserve_bytes_4k(string_lookup::reservation_bytes)}
    , counts_{Positive<std::uint32_t>{string_lookup::bucket_count}}
    , generic_{Positive<std::uint32_t>{external_string_capacity}} {
    counts_.add_defaulted(string_lookup::bucket_count);
}

StringLookup::~StringLookup() noexcept {
    memory::release_bytes(buckets_);
}

StringLookup::StringLookup(StringLookup&& other) noexcept
    : buckets_{std::exchange(other.buckets_, nullptr)}
    , counts_{std::move(other.counts_)}
    , generic_{std::move(other.generic_)} {}

auto StringLookup::operator=(StringLookup&& other) noexcept -> StringLookup& {
    if (this != &other) {
        memory::release_bytes(buckets_);
        buckets_ = std::exchange(other.buckets_, nullptr);
        counts_ = std::move(other.counts_);
        generic_ = std::move(other.generic_);
    }

    return *this;
}

auto StringLookup::find_generic(std::string_view text, Strings const& strings) const noexcept
    -> std::optional<StringId> {
    auto const bytes{strings.bytes()};
    auto const* counts{strings.slices().counts()};
    auto const* offsets{strings.slices().offsets()};

    for (auto const id : generic_) {
        assert(detail::is_external(id));
        auto const index{id.payload()};
        assert(index < strings.slices().size());
        if (counts[index] != text.size()) {
            continue;
        }

        if (std::string_view{bytes.data() + offsets[index], text.size()} == text) {
            return id;
        }
    }

    return std::nullopt;
}

auto StringLookup::find(std::string_view text, Strings const& strings) const noexcept
    -> std::optional<StringId> {
    if (text.size() > string_lookup::max_bucket_length) {
        return find_generic(text, strings);
    }

    return string_lookup::with_bucket(
        text,
        [&]<typename Lane, std::size_t N>(
            std::uint32_t index,
            std::array<Lane, N> const& key) noexcept -> std::optional<StringId> {
            auto const count{counts_[index]};
            if (count == 0) {
                return std::nullopt;
            }

            auto const* bucket{buckets_ + index * string_lookup::bucket_bytes};
            auto const match{
                string_lookup::search(reinterpret_cast<Lane const*>(bucket), count, key)};
            if (match < count) {
                return reinterpret_cast<StringId const*>(bucket + string_lookup::key_bytes)[match];
            }

            if (count == string_lookup::capacity(N * sizeof(Lane))) {
                return find_generic(text, strings);
            }
            return std::nullopt;
        });
}

void StringLookup::insert(std::string_view text, StringId id) noexcept {
    if (text.size() > string_lookup::max_bucket_length) {
        generic_.push_back(id);
        return;
    }

    string_lookup::with_bucket(text,
                               [&]<typename Lane, std::size_t N>(
                                   std::uint32_t index, std::array<Lane, N> const& key) noexcept {
                                   auto& count{counts_[index]};
                                   if (count == string_lookup::capacity(N * sizeof(Lane))) {
                                       generic_.push_back(id);
                                       return;
                                   }

                                   auto* bucket{buckets_ + index * string_lookup::bucket_bytes};
                                   string_lookup::append(bucket, count, key, id);
                                   ++count;
                               });
}
}
