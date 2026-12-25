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

## Format, generate and check

From the root of a prepared worktree, replace `<path-to-lispb>` with the LispB executable selected by CMake.

```powershell
coj format-files <path-to-lispb> --changed
cmake --build --preset ioj --target generate-code
cmake --build --preset ioj --target check-generated-code
```

[Compiler architecture](ARCHITECTURE.md)
