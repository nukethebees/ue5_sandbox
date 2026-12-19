#pragma once

#include <lispb/cpp/indices.h>

#include <cassert>
#include <cstdint>

namespace lispb::cpp {

struct StandardTypes {
    // Select the smallest fixed-width integer that holds the requested bits.
    auto integer(std::uint32_t bits, bool is_signed = false) const -> CppTypeId {
        assert(bits > 0 && bits <= 64);

        if (bits <= 8) {
            return is_signed ? i8 : u8;
        }

        if (bits <= 16) {
            return is_signed ? i16 : u16;
        }

        if (bits <= 32) {
            return is_signed ? i32 : u32;
        }

        return is_signed ? i64 : u64;
    }

    auto is_signed_integer(CppTypeId type) const -> bool {
        return type == i8 || type == i16 || type == i32 || type == i64;
    }

    CppTypeId u8;
    CppTypeId u16;
    CppTypeId u32;
    CppTypeId u64;
    CppTypeId i8;
    CppTypeId i16;
    CppTypeId i32;
    CppTypeId i64;
    CppTypeId f32;
    CppTypeId f64;
    CppTypeId bool_;
    CppTypeId void_;
    CppTypeId char_;
    CppTypeId unsigned_char;
    CppTypeId size_t;
    CppTypeId string_view;
    CppTypeId array;
    CppTypeId optional;
    CppTypeId numeric_limits;
    CppTypeId same_as;
    CppTypeId is_trivially_copyable_v;

    // Functions and values use the same scope-aware symbol references as types.
    CppTypeId to_underlying;
    CppTypeId unreachable;
    CppTypeId nullopt;
};

} // namespace lispb::cpp
