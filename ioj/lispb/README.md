# LispB

LispB generates C++ headers and Scheme constructors from schemas.

## Define a record

Edit a [schema](../../lispb/schema/) or add a new `.lispb` file to the
[appropriate CMake source list](CMakeLists.txt). This example generates `game::Point`.

```lisp
(import common-scalars float32)

(record point
  (member x float32)
  (member y float32))

(export-cpp
  (header "include/game/point.h" (namespace game point)))
```

## Numbers and arithmetic

Every number needs a suffix. Use `i1` through `i64` for signed integers and
`u1` through `u64` for unsigned integers, as in `-3i8` and `0xffu8`.
Floats require `f32` or `f64`, as in `0.5f32` and `1e3f64`.

`+`, `-`, `*` and `/` require at least two operands of the same fundamental
numeric type. The result keeps that exact type.
Scalar member initializers must match the member's underlying fundamental type exactly.

## Bind values and call functions

`define` and `let` can bind any symbol to a value, including a built-in function.
Schema names still require valid identifiers. A `let` exposes its bindings only
to its single body expression, so `height` uses the outer `width` here.

```lisp
(define area
  (let ((width 4u32))
    (let ((width 6u32) (height width))
      (* width height))))                     ; 24u32

(define add +)
(define sum (add 4i8 8i8))                    ; 12i8
(define total ((let ((op +)) op) 4f32 8f32))  ; 12f32
```

## Format, generate and check

From the root of a prepared worktree, replace `<path-to-lispb>` with the LispB executable selected by CMake.

```powershell
coj format-files <path-to-lispb> --changed
cmake --build --preset ioj --target generate-code
cmake --build --preset ioj --target check-generated-code
```

[Compiler architecture](ARCHITECTURE.md)
