# Format LispB sources

Run `coj format --changed` for working-tree changes or `cmake --workflow --preset format` for the whole project. Both run clang-format before formatting LispB.

Use `lispb fmt all <file>` for a LispB source or C++ file containing LispB raw strings. The formatter reads `.lispb-format` in the working directory and defaults to 100 columns and two-space indentation.

# Generate code

Edit the sources listed in [CMake](CMakeLists.txt). From a prepared worktree, regenerate the committed files and check for stale output.

```powershell
cmake --build --preset ioj --target generate-code
cmake --build --preset ioj --target check-generated-code
```

## Compiler commands

[Compiler architecture and stage contracts](ARCHITECTURE.md)

Supply the output directory after the action. Use `--` to introduce the complete list of source files. Paths are relative to the working directory.

```powershell
lispb --compile generated -- records.lispb common-scalars.lispb
lispb --check generated -- records.lispb common-scalars.lispb
```

Each file defines a module named by its exact filename stem, unique within the compilation. Place all imports at the start of the file, before any other forms. Import values, macros and declarations directly from the module that defines them, for example `(import common-scalars uint32)`. This includes declarations created by macros.

Supply source files in any order. Modules can import from each other. Cyclic value definitions, recursive aggregates and cycles between nested tables are errors. Each module contributes its output requests once, even if no other module imports it.

| Operation | Result |
|---|---|
| `--check` | Report missing or changed output files without writing them. |
| `--compile` | Write only missing or changed output files. |

Both commands consider only the current compilation. Delete obsolete generated files when removing or renaming declarations.

Immutable `(define name expression)` bindings allow macro calls, arithmetic and forward references to other definitions. Each expression must expand to a single form. After expanding macros in all modules, LispB registers all definitions before evaluating their expressions.

### Values and quotation

```lisp
(record foo
  (member capacity uint32 :default (* 1024 64)))
```

The default capacity is the integer 65536. Arithmetic requires operands of one kind and preserves that precision through each operation. Addition and multiplication accept any number of operands with integer identities 0 and 1. Subtraction accepts unary negation or successive subtraction. Division needs at least two operands. It proceeds left to right, truncating each integer quotient toward zero. Overflow, division by zero and nonfinite results produce source diagnostics.

#### Numeric literals

| Kind | Syntax and examples |
| --- | --- |
| Integer | Decimal digits, `0x` hexadecimal digits, or `0b` binary digits. Leading zeros are decimal, so `010` is 10. `0xFF` is 255 and `0b1010` is 10. Uppercase radix prefixes are accepted. |
| Float64 | A decimal point, an exponent, or an explicit `f64` suffix. Examples include `5.0`, `5.`, `.5`, `5f64`, `1e3`, and `1e3f64`. |
| Float32 | A decimal number with an explicit `f32` suffix. Examples include `5f32`, `5.5f32`, and `1e3f32`. |

Any numeric literal may begin with `+` or `-`. An exponent uses `e` or `E`, an optional sign, and one or more decimal digits. Integer magnitudes range through `UINT64_MAX`. Floating-point literals are rounded directly to their specified precision and preserve negative zero. The lexer reports malformed or out-of-range literals, including octal prefix syntax such as `0o10` and the old suffix in `5.0f`.

In ordinary expressions and macro bodies, `quote` returns its single operand as syntax. For example, `'name` and `(quote name)` both return the symbol without looking up its value.

Record member defaults accept numbers, booleans and tagged C++ fragments such as `#cpp{Vector3::zero()}cpp#`. The evaluator supports strings, but a string cannot initialize a record member.

### Template macros

Macros receive unevaluated syntax through positional parameters. A final `&rest` parameter collects the remaining arguments as a list. A macro body can look up only its parameters and `for/list` bindings. To use arithmetic or a defined value in a definition or initializer, return the expression as syntax for ordinary evaluation after expansion.

Only macro bodies support `quasiquote` and `for/list`. A backquote (`quasiquote`) starts a template. Use `,` (`unquote`) to insert one form or `,@` (`unquote-splicing`) to insert the elements of a list. A quasiquote inside an unquote starts an independent template.

When an imported macro returns syntax, helper calls written in its template resolve in the defining module. Calls supplied as arguments resolve in the caller's module.

```lisp
(defmacro fields (type &rest rows)
  `(splice ,@(for/list ((name value) rows)
               `(member ,name ,type :default ,value))))

(record limits (fields uint32 (players 4) (ships (* 4 8))))
```

`for/list` destructures each row into `name` and `value`. A row binding shadows an enclosing parameter of the same name for that row. The inner template can still use the enclosing `type` parameter. The outer template inserts the resulting members into `splice`, which expands them as siblings in the record.

## Records and tables

Use lowercase kebab-case for logical names, including bindings and macro parameters.
Names match `[a-z][a-z0-9]*(-[a-z0-9]+)*`. Imports and references use the exact spelling.

| Logical name | C++ | Scheme |
| --- | --- | --- |
| Type `screen-resolution` | `ScreenResolution` | `screen-resolution` |
| Member `screen-width` | `screen_width` | `:screen-width` |
| Enumerator `fire-secondary` | `FireSecondary` | Serialized spelling or `fire-secondary` |

C++ uses PascalCase for types and enumerators and snake_case for members and columns.
`to_string` returns the C++ enumerator name. `to_display_string` uses that name unless a display label is supplied.
Explicit serialized names, C++ namespaces, mappings and raw fragments preserve their spelling.

| Declaration | Representation |
| --- | --- |
| `record` | One aggregate with ordinary C++ members |
| `packed-record` | One value with consecutive bit fields |
| `tagged-union` | A high-bit tag above space for the largest payload |
| `table` | A single-allocation collection of rows stored by column |

Use a top-level `export-cpp` to choose an existing C++ spelling or generate definitions in a header. An integer can supply a packed width without a C++ representation. A `map` supplies a native spelling and optional include for a logical declaration. Only a `header` owns a definition for the dependency walk. Leave a type unexported to use it only in the schema. See [common scalars](../../lispb/schema/common-scalars.lispb) for shared numeric types.

```lisp
(integer-scalar uint8 :bit-width 8)
(floating-point float32 :format ieee754-binary32)
(integer-scalar grid-cell-count :bit-width 32)
(record point (member x float32) (member y float32))

(export-cpp
  (map uint8 "std::uint8_t" :header "cstdint")
  (map float32 "float")
  (map point "math::Point" :header "math/point.h")
  (header "include/game/grid.h" (namespace game grid-cell-count)))
```

Floating-point declarations support `ieee754-binary32` and `ieee754-binary64`. Analysis rounds numeric member initializers to the declared precision, converts integers directly and preserves signed floating-point zero. A value outside the destination range is an error even without an export.

Recognized C++ scalar mappings must match the logical category. Integer storage must match signedness and cover the declared width, including named codes. Map binary32 to `float` and binary64 to `double`. LispB trusts project type names and aliases. The C++ compiler checks their compatibility.

Use a bare name such as `point` to refer to a local or imported type declaration. The built-in `bool` takes one packed bit and needs no declaration or map.

Group maps, headers and posts in one `export-cpp` at the end of each module. Multiple blocks are allowed. Each header accepts optional `:prelude` and `:epilogue` text. List names directly for global scope or inside one `namespace`. Generated includes use the path after `include/`, or the filename for other paths.

Use `(post type #cpp{...}cpp#)` to append opaque C++ text after the generated members of a record or packed value. Posts keep their encounter order and the current access level. A post does not export the type or infer dependencies. Request the header separately and supply any extra includes in its prelude.

```lisp
(record label)
(export-cpp
  (header "include/game/label.h" :prelude ("#include <string_view>") label)
  (post label #cpp{static constexpr std::string_view text() { return "Ready"; }}cpp#))
```

```lisp
(import ioj-vectors vectors3f)

(table line-traces
  (column starts vectors3f)
  (column ends vectors3f))

(export-cpp (header "include/game/traces.h" (namespace game line-traces)))
```

### Table storage and views

Each table generates a move-only owner. Construct it with a maximum row count and a growth increment. The owner reserves virtual address space for every leaf column immediately and commits memory only on demand. A zero maximum needs no reservation.

```cpp
game::LineTraces traces{100'000, 512};
traces.reserve(2);
auto added = traces.unchecked_add_defaulted(2);
added.starts().xs()[0] = 3.0f;
auto second = traces.slice(1, 1);
```

`reserve(required)` grows from the current capacity by at least the increment, up to `max_size()`. Use a zero increment to request only the rows needed. Each column commits in 64 KiB units. `capacity()` reports how many rows fit across all columns, capped at the maximum. Requests above the maximum are fatal.

Reserve space before appending. Both unchecked insertions require `count <= capacity() - size()`, default to one row and return a mutable view of the appended rows. `unchecked_add_defaulted` value-initialises elements, including zeroing scalars. `unchecked_add_uninitialised` runs required default constructors and leaves trivial elements unwritten. Assign them before reading. Column elements must be trivially copyable, trivially destructible, default constructible and copy assignable.

`view()` captures the current row count. `slice(first, count)` borrows a range within those rows. Nested tables return views and leaf columns return spans. Const owners give read-only access throughout. Growth preserves addresses and existing view lengths. Moves transfer the storage to the new owner. Borrowed data expires when its storage is released.

`unchecked_remove_at_swap(index)` fills the gap with the final row. `reset()` clears all rows and retains capacity. Reacquire views after removal or reset.

## Ordinary record constructors

Every ordinary record has one constructor, even without an export. All parameters are required. Every omitted member needs an explicit initializer.

```lisp
(import common-scalars int32)

(record point
  (member x int32)
  (member y int32)
  (member visible bool :default true)
  (constructor y x))
```

| Declaration | Parameters in call order |
| --- | --- |
| No constructor declaration | Members without an initializer, in declaration order |
| `(constructor 'all)` or `(constructor (quote all))` | All members in declaration order |
| `(constructor y x)` | Only `y` and `x` |
| `(constructor all)` | Only the member named `all` |
| `(constructor)` | None |

An initializer on a parameter still applies to native aggregate initialization. Generated C++ records remain aggregates and support designated initialization.

Use `:default 'default` to request the type's default explicitly. For `bool` this gives false. Floating-point values use zero. Integers use the value closest to zero in the declared range, ignoring named codes. An ordinary record must have a zero-argument constructor. Other types do not support propagation. Use `:default #cpp{}cpp#` for native empty braces.

## S7 records and settings

Place `export-s7` beside `export-cpp`. Each request lists one or more local or imported types. Each type needs a C++ header owner and can appear in only one S7 request per compilation.

```lisp
(import common-scalars int32)

(record example
  (member id int32)
  (member count int32 :default 5)
  (constructor 'all))

(export-s7
  (constructors "example.scm" (example (field count :nonnegative true))))
(export-cpp (header "include/game/example.h" (namespace game example)))
```

`(example :count 5 :id 7)` produces `#(:example 7 5)`. Named calls require every member exactly once in any order, including members with native defaults. The vector stores each member in declaration order. The logical constructor must take every member in that order when generating a Scheme function.

| Export syntax | Meaning |
| --- | --- |
| `(constructors "example.scm" example)` | Generate native readers and a Scheme module exporting only the listed constructors. |
| `(readers example)` | Generate native readers only. |
| `:form 'named` | Require keyword arguments (the default). |
| `:form 'positional` | Require arguments in declaration order. |
| `:reader-includes ("game/id_reader.h")` | Supply dependencies for custom readers. |
| `(field count :minimum 0 :maximum 10)` | Check inclusive numeric bounds on a declared member. |

Field rules also accept `:positive true`, `:nonnegative true`, `:finite true` and `:allow-none true`. The latter permits a reader to accept an explicit `:none`. The generic native reader decodes every field and stages values for aggregates that require construction.

An `export-s7` block can mix both requests. Give each `constructors` request a distinct, nonempty output path. Each function and tag uses the logical type name. Scheme tags must be unique across all modules in the compilation. Import the [public module](../../LevelScripts/Libraries/constructors.scm) for authoring conveniences.

[Level inputs](../../lispb/schema/level-inputs.lispb) · [Settings](../../lispb/schema/settings.lispb)

## Enum-indexed arrays

```lisp
(enum-array flight-bindings :index flight-mapping :value physical-key)
(export-s7 (constructors "player-input.scm" flight-bindings))
```

The index enum must declare `:enum-array true` and have contiguous codes starting at zero. C++ export emits an `EnumArray<PhysicalKey, FlightMapping>` alias. S7 export uses the index enum's serialized names in index order for both constructor keywords and `RecordSchema` fields. [Flight bindings](../../lispb/schema/player-input.lispb)

## Packed values

Packed records place members in declaration order, starting at the least significant bit.

Floating-point fields occupy 32 bits for `ieee754-binary32` and 64 bits for `ieee754-binary64`. Packing preserves every bit, including the sign of zero and NaN payloads. Packed records and tagged unions compare, order and hash their raw unsigned storage, so positive and negative zero produce distinct packed values.

The C++ encoding limit is 64 bits. A binary64 field fills an entire packed record and leaves no room for a union tag.

Each member occupies its type’s logical width, even when its standalone C++ storage is wider. The record width is the sum of those widths. Packed records require at least one member. A default-constructed record starts with its `:invalid-value` when supplied and zero otherwise. Records containing unions require explicit construction unless they declare an invalid value. [Entity IDs](../../lispb/schema/ioj-entity-id.lispb)

A packed `tagged-union` requires exactly one `(tag name ...)` declaration. Give each case a unique nonnegative code, implicit or explicit, and an optional payload.

```lisp
(tagged-union command
  (tag command-kind)
  (case move position)
  (case stop))
```

`Command::make_move(position)` selects the case. Read the tag with `kind()` and the active payload with `move()`.

```text
Highest logical bit                            Lowest logical bit
| Discriminator | Unused bits (zero) | Active payload           |
                |<------- Space for the largest payload ------->|
```

`is_valid()` requires a declared discriminator, a valid active payload and zero in every unused bit between them. A case without a payload requires the entire payload region to be zero.

Each union checks only its own logical bits, including when nested in another union or embedded in a packed record. `from_raw()` preserves the supplied bits without validation. Storage padding outside the union’s logical width does not affect its validity.

## Enum-keyed record members

Enums preserve declaration order. An omitted `:value` starts at zero or follows the previous code by one. Generated C++ spells out every resolved code. Select optional generated operations with `:helpers`.

Use `(member move bool :enum-accessor (digital-action move))` in a packed record to generate `get(DigitalAction)` and `set(DigitalAction, bool)`. These runtime switches call the named accessors. One record can map a subset of one enum. Each numeric code must be unique and callers must supply a mapped key.

## C++ integer storage

The generator selects the smallest 8-, 16-, 32- or 64-bit fixed-width integer that fits the logical width. Enums use signed storage exactly when a code is negative. The minimum width includes all declared codes. Use `:bit-width` to reserve additional encoding space. Packed records, tagged unions and integer scalars always use unsigned storage, including scalars with signed values.

## Enum helpers

Use `:helpers` for identifiers, serialized names, display labels, and formatting. String conversions require unique enum values. Mark enum members with groups to generate membership predicates and ordered value arrays. [Simulation enums](../../lispb/schema/ioj-simulation-enums.lispb)
