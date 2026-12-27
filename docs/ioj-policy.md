# Ioj C++ policy

First-party ioj C++ requires maintainer approval for the names in
[restrictions.json](../tools/llvm/policy/restrictions.json) and the structural features below.

## Named restrictions

The JSON object requires four arrays, each of which may be empty. Names and filenames are
strings. Each warning group belongs to `-Wioj-architecture` and can be controlled independently.
Diagnostics identify the configured name.

| Array | Entry | Warning group |
| --- | --- | --- |
| `types` | Object with a required `name` and an optional `factories` array of function names | `-Wioj-restricted-types` |
| `functions` | Function name | `-Wioj-restricted-functions` |
| `variables` | Variable name | `-Wioj-restricted-variables` |
| `includes` | Exact filename as included, without quotes or angle brackets | `-Wioj-restricted-includes` |

Use namespace-qualified identifiers such as `vendor::api::Handle`. Matching follows declarations
through namespace aliases, `using` declarations and standard-library inline namespaces.
Function checks cover calls and references, including taking an address. Use `::name` for global
C-linkage functions. Type checks follow aliases to records and templates
and cover construction, fields, parameters and return types. Alias names and function signatures
cannot be restricted independently.

Each factory belongs to one type. For example, `{"name":"std::future","factories":["std::async"]}`
makes references to `std::async` report the type. Listing it in `functions` also reports the function.
Only `types` has a limit of 63 entries. Unknown keys, duplicate keys, repeated entries within an
array and conflicting factory associations are errors.

Edit the JSON and run the normal policy-enabled build. CMake tracks the file and updates the
compiler arguments for objects and precompiled headers automatically. Audits read the current
file. Rebuild Clang when changing plugin logic or diagnostics.

## Structural restrictions

| Feature | Scope or exemption |
| --- | --- |
| `bool` and `std::optional` fields | Except union members and lambda captures |
| Virtual functions | Except tests and direct overrides of `std::pmr::memory_resource` |
| Exceptions | Except Lispb |
| Union declarations, union types and member access | Except Lispb tests |

Simulation also warns about calls in C-style `for` conditions and constructing views or calling view accessors inside loops.

Ioj builds and policy audits treat naming violations as errors under `-Wioj-naming`.
Functions and variables use snake_case, named records and enums use PascalCase, and boolean
names cannot start with `b_`. Private and protected non-static fields end in an underscore.
PascalCase permits acronyms and digits, and the rule leaves type aliases to their interfaces.

## C++ guidance

These conventions apply to handwritten and generated C++, including Unreal.

* Prefer obvious auto deduction and simple C++ over template metaprogramming. Use braces for control
  flow and one variable/member per declaration and line.
* Prefer named aggregates for pairs and tuples. Use single-precision math in native C++ with
  `Vector2f`, `Vector3f`, `Vector<float, 4>`, `Quaternion4f` and `RigidTransform3f`.
* For trailing-underscore classes, omit get_ on getters unless an external interface requires it or
  the unprefixed name conflicts.
* Order handwritten/generated type declarations: aliases/constants (and supporting nested types),
  constructors, destructor, copy/move members, operators, ordinary functions (including factories),
  then data members. Separate distinct member groups. Put forward declarations before definitions.
* Save nontrivial loop bounds as const locals; resolve repeated long expressions into locals/views.
* Separate guards, validation, setup, transitions, loops and returns with whitespace; leave a blank
  line after control-flow blocks before independent statements.
* Use switch for repeated comparisons with one enum. Prefer in_place/unexpect for expected returns
  when they avoid copies/moves.
* Group large classes by lifecycle/control-flow category, aligning header/source order. Use the
  existing star-banner category style; keep adjacent definitions together within a category.
* Avoid anonymous-namespace source constants because Unreal unity merges translation units.
  Use static constexpr members or inline constexpr constants in a specific named namespace.
* Use one initializer per line with a trailing comma for long/crowded braced lists; keep short lists compact.

**External APIs.** Deduced locals may consume a restricted value supplied by a library. Permission follows copies, moves, references, member access and structured bindings. Storing the value in a field or returning it from a project function requires approval.

```cpp
auto result = vendor::get_result();
auto copy = result;
auto const& ref = copy;
auto [x, y] = ref;
```

**Ordinary builds.** `IOJ_POLICY=AUTO` enables enforcement when the compiler supports it. Use `ON` to require it or `OFF` to disable it. The ioj targets enable `-Wioj-policy`. Architecture violations are errors by default. To collect them as warnings during a build, configure with `-DIOJ_POLICY_WARNINGS_AS_ERRORS=OFF`. Simulation diagnostics follow the target's warnings-as-errors setting, which is on by default.

```powershell
cmake --preset ioj -DIOJ_POLICY=ON
cmake --build --preset ioj
```

**Approved exceptions.** Obtain approval for the exact warning group and scope before adding or
changing a suppression. Ignoring a named restriction group suppresses every name in that category
within the scope. Use `#pragma clang diagnostic push`, the approved `ignored` directive and
`#pragma clang diagnostic pop` around the smallest approved declaration or statement. For members,
wrap the entire class or struct, including its template declaration and closing semicolon.
Guard pragmas with `#ifdef IOJ_NATIVE_POLICY_ACTIVE` in shared code. Search for
`clang diagnostic ignored "-Wioj-` to review approvals.

To check a subsystem without building it, run `coj policy --scope simulation --build-dir out/build/win-x64-clangcl-debug/clang-tidy`. [Audit database setup](clang-tidy.md) · [Rebuild Clang](../tools/llvm/README.md) · [Plugin architecture](../tools/llvm/policy/ARCHITECTURE.md)
