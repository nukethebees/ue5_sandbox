# Format LispB sources

Run `coj format --changed` for working-tree changes or `cmake --workflow --preset format` for the whole project. Both run clang-format before formatting LispB.

Use `lispb fmt <path>` for standalone sources, `lispb fmt cpp <path>` for C++ raw strings with the `lispb` delimiter, or `lispb fmt all <path>` for both. Directories are recursive. Add `--check` to list files needing formatting without writing them. A wrapped import keeps the provider on the opening line and places each imported name on its own continuation line. The formatter reads `.lispb-format` in the working directory and defaults to 100 columns and two-space indentation.

# Generate code and assets

Edit the inputs named in the [project manifest](../../lispb/project.lispb). From a prepared worktree, regenerate committed C++ and check for stale output:

```powershell
cmake --build --preset native --target generate-code
cmake --build --preset native --target check-generated-code
```

## Compiler architecture

```mermaid
flowchart LR
    Source --> Lexer --> Tokens["Typed token columns"]
    Tokens --> Parser --> AST["Syntax forms"]
    AST --> Evaluator --> Declarations["Expanded declarations and bindings"]
    Declarations --> Analysis["Semantic analysis"] --> Models["Validated domain models"]
    Models --> Lowering --> IR["C++ files and material graphs"]
    IR --> Generation --> Artifacts["Text and binary artifacts"]
    Artifacts --> Comparison["Compare with files and inventories"]
    Artifacts --> Publication["Publish files and update inventories"]
```

Run `lispb lispb/project.lispb --compile sandbox-code` to compile an entry module. The manifest registers each source file once and lists its direct dependencies in `:imports`. A file introduces names from a dependency with `(import provider name ...)`. Use `(export name ...)` to expose local or imported names. An entry emits its local and selectively imported declarations.

| Operation | Result |
|---|---|
| `--expand` | Print expanded LispB forms. |
| `--validate` | Analyze the entry and its dependencies. |
| `--dump-ir` | Analyze the entry and print its material graph. Requires exactly one material. |
| `--check` | Lower and generate the analyzed entry, then compare its artifacts and inventory with disk. |
| `--compile` | Lower and generate the analyzed entry, then publish its artifacts and update the inventory. |

Schema, kernel and Slate analysis retain their domain models until the complete entry has passed analysis. Lowering builds C++ IR for these models and generation renders the files together. For materials, the validated node graph already has the representation required by the binary writer. Lowering selects that graph for output and generation serializes it.

Immutable `(define name expression)` bindings allow forward references. Imported macros use their defining file's private bindings. Quoted values remain syntax until a macro produces a declaration. Each output inventory records its defining declaration and selecting entries so shared files survive partial rebuilds.

```mermaid
flowchart LR
    A[Parsed forms] --> E[Macro expansion]
    E --> D[Declaration analysis]
    D --> S[Resolved schema types]
    D --> K[Kernel operations and variants]
    D --> W[Widget document]
    D --> M[Validated MaterialIR]
    S --> C[Typed C++ IR]
    K --> C
    W --> C
    C --> R[C++ source]
    M --> B[Compiled material binary]
```

Each material defaults to a file named after its declaration with the `.smat` extension. An entry can specify `:material-artifacts ((M_Example "Example.smat"))` to choose another output path. The Unreal MaterialSynth commandlet consumes the binary to validate or build the material asset.

### Values and quotation

```mermaid
flowchart LR
    F[Source FormId] --> E[Evaluator]
    E --> V[ValueId]
    V --> P[Origin FormId]
    V --> N[Integer, float, boolean or string payload]
    V --> Q[Syntax FormId]
    Q --> H[Target expression handler]
    N --> D[Domain model]
    H --> D
    D --> I[Target IR]
```

Each evaluated value handle contains its kind and its index within that kind's payload store. A parallel origin column identifies the expression that produced the value. Macro expansion uses the same integer, float32, float64, boolean and string leaf types as the parser and retains the computation span.

```lisp
(record Foo
  (member buffer @uint8 :count (* 1024 64))
  (projections (cpp)))
```

The array count is the integer 65536. Arithmetic requires operands of one kind and preserves that precision through each operation. Addition and multiplication accept any number of operands with integer identities 0 and 1. Subtraction accepts unary negation or successive subtraction. Division needs at least two operands. It proceeds left to right, truncating each integer quotient toward zero. Overflow, division by zero and nonfinite results produce source diagnostics.

#### Numeric literals

| Kind | Syntax and examples |
| --- | --- |
| Integer | Decimal digits, `0x` hexadecimal digits, or `0b` binary digits. Leading zeros are decimal, so `010` is 10. `0xFF` is 255 and `0b1010` is 10. Uppercase radix prefixes are accepted. |
| Float64 | A decimal point, an exponent, or an explicit `f64` suffix. Examples include `5.0`, `5.`, `.5`, `5f64`, `1e3`, and `1e3f64`. |
| Float32 | A decimal number with an explicit `f32` suffix. Examples include `5f32`, `5.5f32`, and `1e3f32`. |

Any numeric literal may begin with `+` or `-`. An exponent uses `e` or `E`, an optional sign, and one or more decimal digits. Integer magnitudes range through `UINT64_MAX`. Floating-point literals are rounded directly to their specified precision and preserve negative zero. The lexer reports malformed or out-of-range literals, including octal prefix syntax such as `0o10` and the old suffix in `5.0f`.

The lexer assigns each literal its type and value before parsing. Evaluation, expansion, and domain analysis must consume typed payloads. Downstream stages must never reinterpret the original numeric spelling. Domain analysis may convert typed values for target properties. C++ generation supplies C++ literal syntax and suffixes.

Quote returns its operand as syntax. Quasiquote preserves a template and evaluates unquotes at matching nesting depth. The reader accepts the long forms `quote`, `quasiquote`, and `unquote` and their apostrophe, backquote and comma prefixes. Expansion shares unchanged forms and appends changed lists and synthesized literal leaves. A synthesized scalar leaf carries its typed payload and the source span of its computation.

```lisp
(expression `(/ (- lhs rhs) ,(* 2 4)))
```

Here LispB computes the divisor 8. The kernel handler lowers subtraction and division for execution on kernel operands. Kernel expression operands, material bindings and material outputs evaluate their argument in LispB. Quote or quasiquote supplies syntax for target analysis. For record initializers and function parameter defaults, use a LispB scalar or a tagged C++ fragment such as `#cpp{Vector3::zero()}cpp#`. Use `#cpp{}cpp#` for empty member value-initialization. A quoted string is a string value. Scheme defaults accept the same scalars and `#s7{…}s7#` for authored Scheme.

Execution currently uses a tree walk. Template macros receive unevaluated forms. A macro can use positional parameters, a final `&rest` parameter, parallel lexical `let` bindings, and `,@` to splice list syntax into a quasiquoted list. Each `(gensym)` produces a fresh identifier. The compiler reserves the `lispb_gensym_` atom prefix for these identifiers.

```lisp
(defmacro square-preview (widget size)
  `(slot Preview (SBox :WidthOverride ,size :HeightOverride ,size (existing ,widget))))
```

| Input | What to edit |
| --- | --- |
| Schema | Define a logical type. Add `(projections (cpp))` for an owning C++ type. [Entity IDs](../../lispb/schema/native_entity_id.lispb) · [External scalar registry](../../lispb/schema/types.lispb) |
| Kernel | Declare operations, operand storage, type sets, and aliasing in a [kernel module](kernel/tests/kernels.lispb). |
| Slate | Declare the static widget tree and slots. Keep dynamic state and event handling in the host. |
| Material | Edit the [source graph](../../unreal/Plugins/SandboxUI/Source/SandboxUI/Private/materials/UiGlowComposite.lispb). For UI glow, run `coj unreal generate-ui-glow-material`. See `coj unreal --help` for other assets. |

Each table header contains its owner, resolved column views, layout and compact views. A resolved view can borrow columns from independent allocations. Call `.resolve()` once before a hot loop. Reacquire views after storage moves or borrowed rows are removed or reordered.

## S7 records and settings

```lisp
(record Weapon :generate-s7-reader true :s7-tag "weapon"
  (member damage float :initializer 5f32 :s7-default "5" :nonnegative true)
  (member count int :required true)
  (projections (cpp)))
```

The Scheme constructor supplies declared defaults and requires the remaining fields. Use `:s7-default` for a Scheme default expression. The constructor resolves field keywords against the schema and rejects unknown or duplicate names. Each instance is a vector with the tag in slot zero followed by every serialized field in schema order. The native reader checks the tag, arity, field types and constraints. Use `:s7-exclude true` for C++-only fields and `:generate-s7-writer true` for serialization. [Level inputs](../../lispb/schema/level_inputs.lispb) · [Settings](../../lispb/schema/settings.lispb)

## Record groups

`(group Mouse mouse_turn_sensitivity invert_mouse_pitch invert_mouse_yaw)` generates `unpack_mouse()`. List existing fields in binding order. Groups may overlap. Each field keeps its original storage.

```cpp
auto [sensitivity, pitch, yaw]{controls.unpack_mouse()};
sensitivity = 0.75f;
pitch = true;
```

An ordinary field binds by reference. A mutable packed flag binds through a proxy that reads and writes its bit. Keep the bindings within the record’s lifetime. Use `:inline-members true` on a packed options member to expose its flags by name in parent groups and Scheme settings. [Controls settings](../../lispb/schema/settings.lispb)

## Packed tagged unions

A packed `tagged-union` owns its discriminator. Declare each case once, with an optional payload and the usual enum value metadata:

```lisp
(tagged-union Command :layout packed
  (tag CommandKind)
  (case Move @Position)
  (case Stop)
  (projections (cpp)))
```

`Command::make_move(position)` selects the case. Read the tag with `kind()` and the active payload with `move()`. The encoding uses the discriminator width plus the largest payload width. Enclosing packed records use this logical width. Use a separate `union` and a record member's `:tag` when the discriminator has an independent position.

## Enum-keyed record members

Use `:enum-accessor (@Enum Enumerator)` on a member to generate `get<Key>()` and `set<Key>(value)`. Ordinary getters return references. Packed accessors use the field's existing read and write operations.

A record may map keys from several enums and may use a subset of each enum. Keys must be unique within the record, including aliases for the same enum value. When all mapped members for an enum have the same access type, use `get(key)` and `set(key, value)` with a mapped runtime key.

## Enum helpers

Use `:helpers` for identifiers, serialized names, display labels, and formatting. String conversions require known, unique enum values. Mark enum members with groups to generate membership predicates and ordered value arrays. [Simulation enums](../../lispb/schema/native_simulation_enums.lispb)
