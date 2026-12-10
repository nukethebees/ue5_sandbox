#pragma once

#include <ioj/single_allocation/compact_view.h>
#include <ioj/single_allocation/concepts.h>
#include <ioj/single_allocation/removal.h>
#include <ioj/soa_permutation.h>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstring>
#include <memory>
#include <memory_resource>
#include <new>
#include <span>
#include <type_traits>
#include <utility>

namespace ioj::soa_storage_detail {

template <typename Source>
    requires (std::is_pointer_v<std::remove_cvref_t<Source>> ||
              requires(Source const& value) { value.data(); })
constexpr auto source_data(Source const& source) noexcept {
    if constexpr (std::is_pointer_v<std::remove_cvref_t<Source>>) {
        return source;
    } else {
        return source.data();
    }
}

// External sources may validate independent columns; generated pointer views validate on
// construction.
template <typename Source>
void validate_source(Source const& source) {
    if constexpr (requires { source.validate(); }) {
        source.validate();
    }
}

template <typename Self,
          typename Base,
          typename Physical = typename Base::soa_schema::columns::physical,
          typename Logical = typename Base::soa_schema::columns::logical,
          typename Equivalent = typename Base::soa_schema::writable_equivalent>
struct OwnerRowOperations;

template <typename Self, typename... Ts>
void set_owner_row(Self& self, std::uint32_t index, Ts const&... values) {
    auto const view{self.view()};
    if constexpr (Self::CompactView::generated_set) {
        view.set(index, values...);
    } else {
        // An authored mutable-view setter can have an independent signature.
        assign_row(view, index, values...);
    }
}

template <typename Self, typename... Ts>
auto append_row(Self& self, Ts... values) -> std::uint32_t {
    // Snapshot arguments before growth can invalidate their source columns.
    auto const index{self.num()};
    self.add_uninitialised(1);
    set_owner_row(self, index, values...);
    return index;
}

template <typename Self, typename Base, typename... Ts, typename... Logical, typename Equivalent>
struct OwnerRowOperations<Self, Base, ColumnTypes<Ts...>, ColumnTypes<Logical...>, Equivalent>
    : Base {
    using implementation_type = OwnerRowOperations;
    using Base::Base;
    void set(std::uint32_t index, Ts... values) {
        set_owner_row(static_cast<Self&>(*this), index, values...);
    }
    void set(std::uint32_t index, Logical... values)
        requires (!std::is_same_v<ColumnTypes<Ts...>, ColumnTypes<Logical...>>)
    {
        set_owner_row(static_cast<Self&>(*this), index, values...);
    }
    void set(std::uint32_t index, Equivalent value)
        requires (!std::is_same_v<Equivalent, NoEquivalentRow>)
    {
        set_owner_row(static_cast<Self&>(*this), index, value);
    }
    auto add(Ts... values) -> std::uint32_t {
        return append_row(static_cast<Self&>(*this), values...);
    }
    auto add(Logical... values) -> std::uint32_t
        requires (!std::is_same_v<ColumnTypes<Ts...>, ColumnTypes<Logical...>>)
    {
        return append_row(static_cast<Self&>(*this), values...);
    }
    auto add(Equivalent value) -> std::uint32_t
        requires (!std::is_same_v<Equivalent, NoEquivalentRow>)
    {
        return append_row(static_cast<Self&>(*this), value);
    }
};

template <bool Overlapping, typename T>
void transfer_n(T* const destination, T const* const source, std::uint32_t const count) noexcept {
    if (count == 0) {
        return;
    }
    auto const bytes{static_cast<std::size_t>(count) * sizeof(T)};
    auto* const output{static_cast<void*>(destination)};
    auto const* const input{static_cast<void const*>(source)};
    if constexpr (Overlapping) {
        std::memmove(output, input, bytes);
    } else {
        std::memcpy(output, input, bytes);
    }
}

// Pair pointer aggregates from the same schema in physical column order.
template <bool Overlapping, typename Destination, typename Source>
void transfer_columns(Destination const& destination,
                      Source const& source,
                      std::uint32_t count) noexcept {
    auto const& [... dst]{destination};
    auto const& [... src]{source};
    (transfer_n<Overlapping>(dst, src, count), ...);
}

// Generated owners supply state and typed column pointers.
template <auto RoundedCapacity, auto GrowthCapacity>
struct StorageOperations {
  protected:
    /* **************************************** */
    // Column access
    /* **************************************** */
    template <typename Byte, StorageOwner Self>
    auto make_data_unchecked(this Self const&, Byte* data, std::size_t blocks) noexcept {
        return Self::Layout::template make_data<typename Self::Layout::template Pointers<Byte>>(
            data, blocks);
    }
    template <StorageOwner Self>
    auto data(this Self& self) noexcept {
        using Byte = std::conditional_t<std::is_const_v<Self>, std::byte const, std::byte>;
        if (self.data_ == nullptr) {
            return typename Self::Layout::template Pointers<Byte>{};
        }
        return self.make_data_unchecked(static_cast<Byte*>(self.data_), self.capacity_blocks());
    }
    template <StorageOwner Self>
    auto data(this Self& self, StorageSize<Self> const offset) noexcept {
        return offset_columns(self.data(), offset);
    }
    template <StorageOwner Self>
    auto capacity_blocks(this Self const& self) noexcept -> std::size_t {
        return self.capacity_ / Self::capacity_granularity;
    }

    template <StorageOwner Self, typename Source>
        requires SoaSourceFor<Source, Self, StorageSize<Self>>
    auto source_pointers(this Self const&, Source const& source) {
        using Result = typename Self::Layout::template Pointers<std::byte const>;
        if constexpr (std::is_base_of_v<StorageState, Source>) {
            return source.data();
        } else if constexpr (std::derived_from<Source, ViewOperations<typename Self::soa_schema>>) {
            return convert_pointers<Result>(source.resolve().physical_pointers());
        } else {
            return Self::soa_schema::with_columns(
                source, [](auto const&... columns) { return Result{source_data(columns)...}; });
        }
    }

    /* **************************************** */
    // Lifetime
    /* **************************************** */
    template <MutableStorage Self>
    void default_construct_columns(this Self& self,
                                   StorageSize<Self> first,
                                   StorageSize<Self> count) {
        auto columns{self.data(first)};
        // Clang creates reserved identifiers for expansion statements.
        // NOLINTNEXTLINE(bugprone-reserved-identifier)
        template for (auto* column : columns) {
            std::uninitialized_value_construct_n(column, count);
        }
    }

    template <typename Owner>
    static void release_storage(Owner& owner) noexcept {
        if (owner.data_ != nullptr) {
            owner.resource_->deallocate(owner.data_,
                                        owner.layout_bytes(owner.capacity_blocks()),
                                        Owner::allocation_alignment);
        }
    }

    // Transfer into a destination with no live allocation, preserving both resources.
    template <typename Owner>
    static void take_storage(Owner& destination, Owner& source) noexcept {
        destination.data_ = std::exchange(source.data_, nullptr);
        destination.num_ = std::exchange(source.num_, 0);
        destination.capacity_ = std::exchange(source.capacity_, 0);
    }

    template <typename Owner>
    static void move_assign(Owner& destination, Owner& source) {
        if (&destination == &source) {
            return;
        }

        if (*destination.resource_ == *source.resource_) {
            release_storage(destination);
            take_storage(destination, source);
        } else {
            // Keep both owners intact until allocation succeeds.
            if (source.num_ > destination.capacity_) {
                destination.reallocate(source.capacity_);
            }
            if (source.num_ > 0) {
                destination.append_columns(source.const_view(), 0, 0, source.num_);
            }
            destination.num_ = std::exchange(source.num_, 0);
        }
    }

    /* **************************************** */
    // Allocation
    /* **************************************** */
  private:
    template <StorageOwner Self>
    void copy_live_columns(this Self& self,
                           std::byte* const new_data,
                           StorageSize<Self> const new_capacity) noexcept {
        auto const source{self.make_data_unchecked(static_cast<std::byte const*>(self.data_),
                                                   self.capacity_blocks())};
        auto const destination{
            self.make_data_unchecked(new_data, new_capacity / Self::capacity_granularity)};
        transfer_columns<false>(destination, source, self.num_);
    }

    template <StorageOwner Self, typename Source>
        requires (!std::is_const_v<Self> && SoaSourceFor<Source, Self, StorageSize<Self>>)
    void append_columns(this Self& self,
                        Source const& source,
                        StorageSize<Self> source_first,
                        StorageSize<Self> first,
                        StorageSize<Self> count) {
        transfer_columns<false>(
            self.data(first), offset_columns(self.source_pointers(source), source_first), count);
    }
    template <StorageOwner Self, typename Source>
        requires (!std::is_const_v<Self> && SoaSourceFor<Source, Self, StorageSize<Self>>)
    void copy_columns_from(this Self& self,
                           Source const& source,
                           StorageSize<Self> source_first,
                           StorageSize<Self> first,
                           StorageSize<Self> count) {
        transfer_columns<true>(
            self.data(first), offset_columns(self.source_pointers(source), source_first), count);
    }
    template <MutableStorage Self>
    void swap_remove_columns(this Self& self,
                             StorageSize<Self> index,
                             StorageSize<Self> source,
                             StorageSize<Self> count) {
        auto const columns{self.data()};
        transfer_columns<false>(
            offset_columns(columns, index), offset_columns(columns, source), count);
    }
    template <MutableStorage Self>
    void swap_remove_indices(this Self& self, std::span<StorageSize<Self> const> indices) {
        auto const columns{self.data()};
        for_each_removal_run(self.num_, indices, [&](auto index, auto source, auto count) {
            transfer_columns<false>(
                offset_columns(columns, index), offset_columns(columns, source), count);
        });
    }

    template <typename Owner>
    static auto allocate_storage(Owner& owner, StorageSize<Owner> const capacity) -> std::byte* {
        auto const bytes{Owner::layout_bytes(
            static_cast<typename Owner::byte_size_type>(capacity / Owner::capacity_granularity))};
        auto* const allocation{owner.resource_->allocate(bytes, Owner::allocation_alignment)};
        // Start the implicit-lifetime column arrays without initializing rows.
        return ::new (allocation) std::byte[bytes];
    }

    template <MutableStorage Self>
    void reallocate(this Self& self, StorageSize<Self> const new_capacity) {
        auto* const new_data{allocate_storage(self, new_capacity)};
        if (self.num_ > 0) {
            self.copy_live_columns(new_data, new_capacity);
        }
        release_storage(self);
        self.data_ = new_data;
        self.capacity_ = new_capacity;
    }

    /* **************************************** */
    // Capacity and mutations
    /* **************************************** */
  public:
    template <StorageOwner Self>
    auto num(this Self const& self) noexcept -> StorageSize<Self> {
        return self.num_;
    }
    template <StorageOwner Self>
    auto capacity(this Self const& self) noexcept -> StorageSize<Self> {
        return self.capacity_;
    }
    template <StorageOwner Self>
    auto is_empty(this Self const& self) noexcept -> bool {
        return self.num_ == 0;
    }
    template <StorageOwner Self>
    auto allocated_bytes(this Self const& self) -> std::size_t {
        return Self::layout_bytes(
            static_cast<std::size_t>(self.capacity_ / Self::capacity_granularity));
    }
    template <MutableStorage Self>
    void reserve(this Self& self, StorageSize<Self> const count) {
        auto const requested{RoundedCapacity(count, Self::capacity_block_bound)};
        if (requested > self.capacity_) {
            self.reallocate(requested);
        }
    }
    template <MutableStorage Self>
    void reset(this Self& self) noexcept {
        self.num_ = 0;
    }
    template <MutableStorage Self>
    void add_uninitialised(this Self& self, StorageSize<Self> const count) {
        assert(count <= Self::max_capacity - self.num_);
        auto const new_num{self.num_ + count};
        if (new_num > self.capacity_) {
            self.reallocate(GrowthCapacity(new_num, self.capacity_, Self::capacity_block_bound));
        }
        self.num_ = new_num;
    }
    template <typename Self, typename Source>
        requires CopyableStorage<Self, Source>
    void copy_elements(this Self& self,
                       StorageSize<Self> const destination,
                       Source const& source,
                       StorageSize<Self> const offset,
                       StorageSize<Self> const count) {
        validate_source(source);
        assert(destination <= self.num_ && count <= self.num_ - destination &&
               offset <= source.num() && count <= source.num() - offset);
        if (count > 0) {
            self.copy_columns_from(source, offset, destination, count);
        }
    }
    template <typename Self, typename Source>
        requires CopyableStorage<Self, Source>
    void copy_element(this Self& self,
                      StorageSize<Self> const destination,
                      Source const& source,
                      StorageSize<Self> const offset) {
        self.copy_elements(destination, source, offset, 1);
    }
    template <typename Self, typename Source>
        requires CopyableStorage<Self, Source>
    auto append_from(this Self& self, Source const& source) -> StorageSize<Self> {
        return self.append_from(source, 0, source.num());
    }
    template <typename Self, typename Source>
        requires CopyableStorage<Self, Source>
    auto append_from(this Self& self,
                     Source const& source,
                     StorageSize<Self> const offset,
                     StorageSize<Self> const count) -> StorageSize<Self> {
        validate_source(source);
        assert(offset <= source.num() && count <= source.num() - offset);
        auto const first{self.num_};
        assert(count <= Self::max_capacity - first);
        if (count == 0) {
            return first;
        }
        // Keep source columns alive until both existing and appended rows have been copied.
        auto const source_columns{offset_columns(self.source_pointers(source), offset)};
        auto const new_num{first + count};
        if (new_num > self.capacity_) {
            auto const new_capacity{
                GrowthCapacity(new_num, self.capacity_, Self::capacity_block_bound)};
            auto* const new_data{allocate_storage(self, new_capacity)};
            if (first > 0) {
                self.copy_live_columns(new_data, new_capacity);
            }
            auto const destination{
                self.make_data_unchecked(new_data, new_capacity / Self::capacity_granularity)};
            transfer_columns<false>(offset_columns(destination, first), source_columns, count);
            release_storage(self);
            self.data_ = new_data;
            self.capacity_ = new_capacity;
        } else {
            transfer_columns<false>(self.data(first), source_columns, count);
        }
        self.num_ = new_num;
        return first;
    }
    template <typename Self, typename Source>
        requires CopyableStorage<Self, Source>
    auto append_from(this Self& self, Source const& source, std::span<std::uint32_t const> indices)
        -> StorageSize<Self> {
        validate_source(source);
        auto const count{checked_row_count(indices.size())};
        [[maybe_unused]] auto const source_count{source.num()};
        for ([[maybe_unused]] auto const index : indices) {
            assert(index < source_count);
        }
        auto const first{self.num_};
        assert(count <= Self::max_capacity - first);
        if (count == 0) {
            return first;
        }

        auto const source_columns{self.source_pointers(source)};
        auto const new_num{first + count};
        if (new_num > self.capacity_) {
            auto const new_capacity{
                GrowthCapacity(new_num, self.capacity_, Self::capacity_block_bound)};
            auto* const new_data{allocate_storage(self, new_capacity)};
            if (first > 0) {
                self.copy_live_columns(new_data, new_capacity);
            }
            auto const destination{offset_columns(
                self.make_data_unchecked(new_data, new_capacity / Self::capacity_granularity),
                first)};
            for (std::uint32_t row{}; row < count; ++row) {
                transfer_columns<false>(offset_columns(destination, row),
                                        offset_columns(source_columns, indices[row]),
                                        1);
            }
            release_storage(self);
            self.data_ = new_data;
            self.capacity_ = new_capacity;
        } else {
            auto const destination{self.data(first)};
            for (std::uint32_t row{}; row < count; ++row) {
                transfer_columns<false>(offset_columns(destination, row),
                                        offset_columns(source_columns, indices[row]),
                                        1);
            }
        }
        self.num_ = new_num;
        return first;
    }
    template <MutableStorage Self>
    void apply_permutation(this Self& self, std::span<StorageSize<Self>> indices) {
        assert(indices.size() == self.num_);
        auto columns{self.data()};
        // Clang creates reserved identifiers for expansion statements.
        // NOLINTNEXTLINE(bugprone-reserved-identifier)
        template for (auto* column : columns) {
            ioj::apply_permutation(std::span{column, self.num_}, indices);
        }
    }
    template <typename Self, typename Compare>
    void sort(this Self& self, Compare&& compare, std::span<std::uint32_t> indices) {
        auto const count{self.num()};
        assert(indices.size() == count);
        for (std::uint32_t index{}; index < count; ++index) {
            indices[index] = index;
        }
        std::sort(indices.begin(),
                  indices.end(),
                  [&self, &compare](std::uint32_t left, std::uint32_t right) {
                      return compare(self, left, right);
                  });
        self.apply_permutation(indices);
    }
    template <typename Self, typename Compare>
    void stable_sort(this Self& self, Compare&& compare, std::span<std::uint32_t> indices) {
        auto const count{self.num()};
        assert(indices.size() == count);
        for (std::uint32_t index{}; index < count; ++index) {
            indices[index] = index;
        }
        std::stable_sort(indices.begin(),
                         indices.end(),
                         [&self, &compare](std::uint32_t left, std::uint32_t right) {
                             return compare(self, left, right);
                         });
        self.apply_permutation(indices);
    }
    template <MutableStorage Self>
    void remove_at_swap(this Self& self, std::span<StorageSize<Self> const> indices) {
        self.swap_remove_indices(indices);
        self.num_ -= static_cast<StorageSize<Self>>(indices.size());
    }
    template <MutableStorage Self>
    void add_defaulted(this Self& self, StorageSize<Self> const count) {
        auto const first{self.num_};
        self.add_uninitialised(count);
        if (count > 0) {
            self.default_construct_columns(first, count);
        }
    }
    template <MutableStorage Self>
    void set_num(this Self& self, StorageSize<Self> const count) {
        if (count > self.num_) {
            self.add_defaulted(count - self.num_);
        } else {
            self.num_ = count;
        }
    }
    template <MutableStorage Self>
    void remove_at_swap(this Self& self,
                        StorageSize<Self> const index,
                        StorageSize<Self> const count) {
        assert(index <= self.num_ && count <= self.num_ - index);
        auto const tail{self.num_ - index - count};
        auto const move_count{std::min(count, tail)};
        if (move_count > 0) {
            self.swap_remove_columns(index, self.num_ - move_count, move_count);
        }
        self.num_ -= count;
    }

    /* **************************************** */
    // Borrowing
    /* **************************************** */
    template <BorrowableStorage Self>
    auto view(this Self&& self) {
        return self.view(0, self.num_);
    }
    template <BorrowableStorage Self>
    auto view(this Self&& self, StorageSize<Self> offset, StorageSize<Self> count) {
        validate_view(&self, offset, count);
        return StorageView<Self>{&self, offset, count};
    }
    template <BorrowableStorage Self>
    auto const_view(this Self&& self) {
        return self.const_view(0, self.num_);
    }
    template <BorrowableStorage Self>
    auto const_view(this Self&& self, StorageSize<Self> offset, StorageSize<Self> count) {
        validate_view(&self, offset, count);
        return StorageConstView<Self>{&self, offset, count};
    }
    template <BorrowableStorage Self>
    auto slice(this Self&& self, StorageSize<Self> offset, StorageSize<Self> count) {
        return self.view(offset, count);
    }
    template <BorrowableStorage Self>
    auto left(this Self&& self, StorageSize<Self> count) {
        return self.view().left(count);
    }
    template <BorrowableStorage Self>
    auto right(this Self&& self, StorageSize<Self> count) {
        return self.view().right(count);
    }
};

} // namespace ioj::soa_storage_detail
