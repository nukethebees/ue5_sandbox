#pragma once

#include <ioj/math_types.h>
#include <ioj/rotator_types.h>

#include <cassert>
#include <cstdint>
#include <type_traits>

namespace ioj {
template <typename T, bool ReadOnly, typename Row>
class Vector2View {
  public:
    using element_type = std::conditional_t<ReadOnly, T const, T>;
    using row_type = Row;

    Vector2View() noexcept = default;

    Vector2View(std::uint32_t size, element_type* xs, element_type* ys) noexcept
        : size_{size}
        , xs_{xs}
        , ys_{ys} {}

    auto size() const noexcept -> std::uint32_t { return size_; }

    auto operator[](std::uint32_t i) const noexcept -> row_type {
        assert(i < size_);
        return row_type{xs_[i], ys_[i]};
    }

    void set(std::uint32_t i, row_type const& value) const noexcept
        requires (!ReadOnly)
    {
        assert(i < size_);
        xs_[i] = value.x();
        ys_[i] = value.y();
    }

    auto slice(std::uint32_t first, std::uint32_t count) const noexcept -> Vector2View {
        assert(first <= size_ && count <= size_ - first);
        return {count, xs_ + first, ys_ + first};
    }

    auto xs() const noexcept -> element_type* { return xs_; }
    auto ys() const noexcept -> element_type* { return ys_; }

  private:
    std::uint32_t size_{0};
    element_type* xs_{nullptr};
    element_type* ys_{nullptr};
};

template <typename T, bool ReadOnly, typename Row>
class Vector3View {
  public:
    using element_type = std::conditional_t<ReadOnly, T const, T>;
    using row_type = Row;

    Vector3View() noexcept = default;

    Vector3View(std::uint32_t size, element_type* xs, element_type* ys, element_type* zs) noexcept
        : size_{size}
        , xs_{xs}
        , ys_{ys}
        , zs_{zs} {}

    auto size() const noexcept -> std::uint32_t { return size_; }

    auto operator[](std::uint32_t i) const noexcept -> row_type {
        assert(i < size_);
        return row_type{xs_[i], ys_[i], zs_[i]};
    }

    void set(std::uint32_t i, row_type const& value) const noexcept
        requires (!ReadOnly)
    {
        assert(i < size_);
        xs_[i] = value.x();
        ys_[i] = value.y();
        zs_[i] = value.z();
    }

    auto slice(std::uint32_t first, std::uint32_t count) const noexcept -> Vector3View {
        assert(first <= size_ && count <= size_ - first);
        return {count, xs_ + first, ys_ + first, zs_ + first};
    }

    auto xs() const noexcept -> element_type* { return xs_; }
    auto ys() const noexcept -> element_type* { return ys_; }
    auto zs() const noexcept -> element_type* { return zs_; }

  private:
    std::uint32_t size_{0};
    element_type* xs_{nullptr};
    element_type* ys_{nullptr};
    element_type* zs_{nullptr};
};

template <typename T, bool ReadOnly, typename Row>
class Vector4View {
  public:
    using element_type = std::conditional_t<ReadOnly, T const, T>;
    using row_type = Row;

    Vector4View() noexcept = default;

    Vector4View(std::uint32_t size,
                element_type* xs,
                element_type* ys,
                element_type* zs,
                element_type* ws) noexcept
        : size_{size}
        , xs_{xs}
        , ys_{ys}
        , zs_{zs}
        , ws_{ws} {}

    auto size() const noexcept -> std::uint32_t { return size_; }

    auto operator[](std::uint32_t i) const noexcept -> row_type {
        assert(i < size_);
        return row_type{xs_[i], ys_[i], zs_[i], ws_[i]};
    }

    void set(std::uint32_t i, row_type const& value) const noexcept
        requires (!ReadOnly)
    {
        assert(i < size_);
        xs_[i] = value.x();
        ys_[i] = value.y();
        zs_[i] = value.z();
        ws_[i] = value.w();
    }

    auto slice(std::uint32_t first, std::uint32_t count) const noexcept -> Vector4View {
        assert(first <= size_ && count <= size_ - first);
        return {count, xs_ + first, ys_ + first, zs_ + first, ws_ + first};
    }

    auto xs() const noexcept -> element_type* { return xs_; }
    auto ys() const noexcept -> element_type* { return ys_; }
    auto zs() const noexcept -> element_type* { return zs_; }
    auto ws() const noexcept -> element_type* { return ws_; }

  private:
    std::uint32_t size_{0};
    element_type* xs_{nullptr};
    element_type* ys_{nullptr};
    element_type* zs_{nullptr};
    element_type* ws_{nullptr};
};

template <typename T, bool ReadOnly, typename Row>
class Rotator3View {
  public:
    using element_type = std::conditional_t<ReadOnly, T const, T>;
    using row_type = Row;

    Rotator3View() noexcept = default;

    Rotator3View(std::uint32_t size,
                 element_type* pitches,
                 element_type* yaws,
                 element_type* rolls) noexcept
        : size_{size}
        , pitches_{pitches}
        , yaws_{yaws}
        , rolls_{rolls} {}

    auto size() const noexcept -> std::uint32_t { return size_; }

    auto operator[](std::uint32_t i) const noexcept -> row_type {
        assert(i < size_);
        return row_type{pitches_[i], yaws_[i], rolls_[i]};
    }

    void set(std::uint32_t i, row_type const& value) const noexcept
        requires (!ReadOnly)
    {
        assert(i < size_);
        pitches_[i] = value.pitch;
        yaws_[i] = value.yaw;
        rolls_[i] = value.roll;
    }

    auto slice(std::uint32_t first, std::uint32_t count) const noexcept -> Rotator3View {
        assert(first <= size_ && count <= size_ - first);
        return {count, pitches_ + first, yaws_ + first, rolls_ + first};
    }

    auto pitches() const noexcept -> element_type* { return pitches_; }
    auto yaws() const noexcept -> element_type* { return yaws_; }
    auto rolls() const noexcept -> element_type* { return rolls_; }

  private:
    std::uint32_t size_{0};
    element_type* pitches_{nullptr};
    element_type* yaws_{nullptr};
    element_type* rolls_{nullptr};
};

template <bool ReadOnly>
using Vec2fView = Vector2View<float, ReadOnly, Vector2f>;

template <bool ReadOnly>
using Vec3fView = Vector3View<float, ReadOnly, Vector3f>;

template <bool ReadOnly>
using Vec4fView = Vector4View<float, ReadOnly, Vector<float, 4>>;

template <bool ReadOnly>
using Quat4fView = Vector4View<float, ReadOnly, Quaternion4f>;

template <bool ReadOnly>
using Rotator3fView = Rotator3View<float, ReadOnly, Rotator3f>;

template <typename Table>
auto vectors(Table& table) noexcept -> Vec3fView<std::is_const_v<Table>> {
    return {table.size(), table.xs(), table.ys(), table.zs()};
}

template <typename Table>
auto rotators(Table& table) noexcept -> Rotator3fView<std::is_const_v<Table>> {
    return {table.size(), table.pitches(), table.yaws(), table.rolls()};
}
}
