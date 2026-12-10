# Format LispB sources

Run `coj format --changed` for working-tree changes or `cmake --workflow --preset format` for the whole project. Both run clang-format before formatting LispB.

Use `lispb fmt <path>` for standalone sources, `lispb fmt cpp <path>` for C++ raw strings with the `lispb` delimiter, or `lispb fmt all <path>` for both. Directories are recursive. Add `--check` to list files needing formatting without writing them. The formatter reads `.lispb-format` in the working directory and defaults to 100 columns and two-space indentation.

# Generate code and assets

Edit the inputs named in the [project manifest](../../lispb/project.lispb). From a prepared worktree, regenerate committed C++ and check for stale output:

```powershell
cmake --build --preset native --target generate-code
cmake --build --preset native --target check-generated-code
```

```mermaid
flowchart LR
    S[Schema] --> G[Resolved type graph]
    G --> I[Typed C++ IR]
    K[Kernel operations] --> I
    W[Slate widget trees] --> I
    I --> C[C++ source]
    M[Material graphs] --> U[Unreal material assets]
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
  (member damage float :initializer 5.f :s7-default "5" :nonnegative true)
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
