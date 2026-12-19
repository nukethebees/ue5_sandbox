# Format LispB sources

Run `coj format --changed` for working-tree changes or `cmake --workflow --preset format` for the whole project. Both run clang-format before formatting LispB.

Use `lispb fmt all <file>` for a LispB source or C++ file containing LispB raw strings. The formatter reads `.lispb-format` in the working directory and defaults to 100 columns and two-space indentation.

# Generate code

Edit the sources listed in [CMake](CMakeLists.txt). From a prepared worktree, regenerate committed artifacts and check for stale output.

```powershell
cmake --build --preset ioj --target generate-code
cmake --build --preset ioj --target check-generated-code
```

## Compiler commands

[Compiler architecture and stage contracts](ARCHITECTURE.md)

Following the options, use `--` to introduce the complete list of source files. Paths are relative to the working directory.

```powershell
lispb --compile example generated -- records.lispb common-scalars.lispb
lispb --check example generated -- records.lispb common-scalars.lispb
```

Each file defines a module named by its exact filename stem, unique within the compilation. Import values, macros and declarations directly from the module that defines them, for example `(import common-scalars UInt32)`. This includes declarations created by macros.

Files can appear in any order and import from each other. Cyclic value definitions and recursive by-value types are errors. Every supplied file contributes its output requests once, including files with no importers.

The first two arguments after the action identify the inventory owner and output directory. Supply `--other-root <directory>` for each overlapping inventory. To transfer a path or retire an owner, remove its output requests and recompile that owner first.

Use `--reference <file> <tag>...` before `--` to generate a Scheme reference from the named records and their nested records.

| Operation | Result |
|---|---|
| `--check` | Compare generated artifacts and inventory with disk without writing them. |
| `--compile` | Publish generated artifacts and update the inventory. |

Immutable `(define name expression)` bindings allow forward references. Imported macros resolve names in their defining file. Quoted values remain syntax until a macro produces a declaration.

### Values and quotation

```lisp
(record Foo
  (member buffer UInt8 :count (* 1024 64)))
```

The array count is the integer 65536. Arithmetic requires operands of one kind and preserves that precision through each operation. Addition and multiplication accept any number of operands with integer identities 0 and 1. Subtraction accepts unary negation or successive subtraction. Division needs at least two operands. It proceeds left to right, truncating each integer quotient toward zero. Overflow, division by zero and nonfinite results produce source diagnostics.

#### Numeric literals

| Kind | Syntax and examples |
| --- | --- |
| Integer | Decimal digits, `0x` hexadecimal digits, or `0b` binary digits. Leading zeros are decimal, so `010` is 10. `0xFF` is 255 and `0b1010` is 10. Uppercase radix prefixes are accepted. |
| Float64 | A decimal point, an exponent, or an explicit `f64` suffix. Examples include `5.0`, `5.`, `.5`, `5f64`, `1e3`, and `1e3f64`. |
| Float32 | A decimal number with an explicit `f32` suffix. Examples include `5f32`, `5.5f32`, and `1e3f32`. |

Any numeric literal may begin with `+` or `-`. An exponent uses `e` or `E`, an optional sign, and one or more decimal digits. Integer magnitudes range through `UINT64_MAX`. Floating-point literals are rounded directly to their specified precision and preserve negative zero. The lexer reports malformed or out-of-range literals, including octal prefix syntax such as `0o10` and the old suffix in `5.0f`.

Quote returns its operand as syntax. Quasiquote preserves a template and evaluates unquotes at matching nesting depth. The reader accepts the long forms `quote`, `quasiquote`, and `unquote` and their apostrophe, backquote and comma prefixes. Expansion shares unchanged forms and appends changed lists and synthesized literal leaves. A synthesized scalar leaf carries its typed payload and the source span of its computation.

Record member defaults accept LispB scalars and tagged C++ fragments such as `#cpp{Vector3::zero()}cpp#`. A quoted string is a string value.

Execution currently uses a tree walk. Template macros receive unevaluated forms. A macro can use positional parameters, a final `&rest` parameter, parallel lexical `let` bindings, and `,@` to splice list syntax into a quasiquoted list. Each `(gensym)` produces a fresh identifier. The compiler reserves the `lispb_gensym_` atom prefix for these identifiers.

## Records and tables

Schema identifiers preserve case. Both `Max-Speed` and `Max_Speed` name the C++ field
`Max_Speed` and the Scheme keyword `:Max-Speed`. Declaring both in one record is a
duplicate. Literal strings and native C++ expressions keep their original text.

| Declaration | Representation |
| --- | --- |
| `record` | One aggregate with ordinary C++ members |
| `packed-record` | One value with consecutive bit fields |
| `tagged-union` | A tag followed by space for the largest case |
| `table` | A single-allocation collection of rows stored by column |

Use a top-level `export-cpp` to choose an existing C++ spelling or generate definitions in a header. An integer can supply a packed width without a C++ representation. Declare native types with `external-type`. Each `map` supplies a C++ representation for a declared type. See [common scalars](../../lispb/schema/common-scalars.lispb) for shared numeric types.

```lisp
(integer-scalar UInt8 :bit-width 8)
(floating-point Float32 :format ieee754-binary32)
(integer-scalar GridCellCount :bit-width 32)
(external-type Point)

(export-cpp
  (map UInt8 "std::uint8_t" :header "cstdint")
  (map Float32 "float")
  (map Point "math::Point" :header "math/point.h")
  (header "include/game/grid.h" (namespace game GridCellCount)))
```

Where a type is expected, a bare name such as `Point` refers to a local or imported type declaration. The built-in `bool` takes one packed bit and needs no declaration or map. Use `(type-ref Point :const true :form reference)` for a const reference. Other forms are `pointer` and `rvalue-reference`.

Group maps, headers and posts in one `export-cpp` at the end of each module. Multiple blocks are allowed. Each header accepts optional `:prelude` and `:epilogue` text. List names directly for global scope or inside one `namespace`. Generated includes use the path after `include/`, or the filename for other paths.

Use `(post Type #cpp{...}cpp#)` to append opaque C++ text after the generated members of a record or packed value. Posts keep their encounter order and the current access level. A post does not export the type or infer dependencies. Request the header separately and supply any extra includes in its prelude.

```lisp
(record Label)
(export-cpp
  (header "include/game/label.h" :prelude ("#include <string_view>") Label)
  (post Label #cpp{static constexpr std::string_view text() { return "Ready"; }}cpp#))
```

```lisp
(import ioj-vectors Vectors3f)

(table LineTraces
  (column starts Vectors3f)
  (column ends Vectors3f))

(export-cpp (header "include/game/traces.h" (namespace game LineTraces)))
```

An unqualified table value contributes its columns recursively. Other column types store one element per row. Use `traces.starts().xs()` to access the first nested column.

Each table header contains its owner, resolved column views, layout and compact views. A resolved view can borrow columns from independent allocations. Call `.resolve()` once before a hot loop. Reacquire views after storage moves or borrowed rows are removed or reordered.

## S7 records and settings

```lisp
(import common-scalars Int32 Float32)
(import sandbox-types ioj_vector_3f)

(record Example
  (member id Int32)
  (member count Int32 :default 5 :nonnegative true)
  (member position ioj_vector_3f :default 'default)
  (member cached_value Float32 :default 0f32 (s7 :exclude true))
  (projections (s7 :tag "example")))
```

| Ordinary member | C++ aggregate initializer | Inferred Scheme argument |
| --- | --- | --- |
| No default | No initializer | Required |
| `:default 5` | `{5}` | Optional, defaults to 5 |
| `:default 'default` | `{}` | Optional, uses the type's registered Scheme default |
| `:default #cpp{...}cpp#` | Authored C++, including `#cpp{}cpp#` for `{}` | Required |
| `(s7 :exclude true)` | Unchanged | Omitted |

Set the Scheme value for `'default` on the corresponding [declaration](../../lispb/schema/sandbox-types.lispb), for example `(s7 :default #s7{#(0 0 0)}s7#)` on `ioj_vector_3f`. Packed integer defaults specify the encoded value.

Add `(constructor all)` to require all visible fields, `(constructor id count)` to require exactly those fields, or `(constructor)` to make every field optional. Optional fields need a scalar or registered default and accept keyword overrides. Use schema field names, including flattened packed fields. Positional records require every visible field.

The top-level `(s7-constructors "LevelScripts/Libraries/constructors.scm")` form publishes [constructors.scm](../../LevelScripts/Libraries/constructors.scm). Import constructors by name. Use `:positional true` for positional arguments or `:constructor false` to register a schema without exporting a constructor. Add custom reader headers with `:reader-includes`.

Each vector stores the tag followed by visible fields in declaration order. The native reader checks the tag, arity, field types and constraints. [Level inputs](../../lispb/schema/level-inputs.lispb) · [Settings](../../lispb/schema/settings.lispb)

## Enum-indexed arrays

```lisp
(enum-array FlightBindings
  :index FlightMapping
  :value PhysicalKey
  (projections (s7 :tag "flight-bindings")))
```

The index enum must declare `:enum-array true` and have contiguous codes starting at zero. The C++ projection emits an `EnumArray<PhysicalKey, FlightMapping>` alias. The s7 projection uses the index enum's serialized names in index order for both constructor keywords and `RecordSchema` fields. It accepts only `:tag`. [Flight bindings](../../lispb/schema/player-input.lispb)

## Record groups

`(group Mouse mouse_turn_sensitivity invert_mouse_pitch invert_mouse_yaw)` generates `unpack_mouse()`. List existing fields in binding order. Groups may overlap. Each field keeps its original storage.

```cpp
auto [sensitivity, pitch, yaw]{controls.unpack_mouse()};
sensitivity = 0.75f;
pitch = true;
```

An ordinary field binds by reference. A mutable packed flag binds through a proxy that reads and writes its bit. Keep the bindings within the record’s lifetime. Use `:inline-members true` on a packed options member to expose its flags by name in parent groups and Scheme settings. [Controls settings](../../lispb/schema/settings.lispb)

## Packed values

Packed records place members in declaration order, starting at the least significant bit.

Each member takes its type's encoded width multiplied by its element count. A nested type uses its logical width even when its standalone C++ storage is wider. Use `:bits` on the enclosing type for additional space. An empty `(packed-record Padding2 :bits 2)` without a projection can occupy a gap between members. [Entity IDs](../../lispb/schema/ioj-entity-id.lispb)

A packed `tagged-union` requires exactly one `(tag Name ...)` declaration. Give each case a unique nonnegative code, implicit or explicit, and an optional payload.

```lisp
(tagged-union Command
  (tag CommandKind)
  (case Move Position)
  (case Stop))
```

`Command::make_move(position)` selects the case. Read the tag with `kind()` and the active payload with `move()`. The encoding uses the discriminator width plus the largest payload width. Enclosing packed records use this logical width.

## Enum-keyed record members

Enums preserve declaration order. An omitted `:value` starts at zero or follows the previous code by one. Generated C++ spells out every resolved code. Select optional generated operations with `:helpers`.

Use `:enum-accessor (Enum Enumerator)` on a member to generate `get<Key>()` and `set<Key>(value)`. Ordinary getters return references. Packed accessors use the field's existing read and write operations.

A record may map keys from several enums and may use a subset of each enum. Keys must be unique within the record, including aliases for the same enum value. When all mapped members for an enum have the same access type, use `get(key)` and `set(key, value)` with a mapped runtime key.

## C++ integer storage

The generator selects the smallest 8-, 16-, 32- or 64-bit fixed-width integer that fits the logical width. Enums use signed storage exactly when a code is negative. The minimum width includes all codes, including sentinels and count values. Use `:bit-width` to reserve additional encoding space. Packed records, tagged unions and integer scalars always use unsigned storage, including scalars with signed values.

## Enum helpers

Use `:helpers` for identifiers, serialized names, display labels, and formatting. String conversions require unique enum values. Mark enum members with groups to generate membership predicates and ordered value arrays. [Simulation enums](../../lispb/schema/ioj-simulation-enums.lispb)
