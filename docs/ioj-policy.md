# Ioj C++ policy

First-party ioj C++ requires maintainer approval for the following features.

| Feature | Scope or exemption |
| --- | --- |
| Standard types `pair`, `tuple`, `variant`, `any`, `deque`, `list`, `forward_list`, `multimap`, `multiset`, `shared_ptr`, `weak_ptr`, `function`, `move_only_function`, `future`, `promise`, `packaged_task`, `regex` | Includes explicit construction, factories, aliases, fields and project-defined return or parameter types |
| `Vector2d`, `Vector3d`, `Vector4d`, `Quaternion4d`, `Transform3d` | Architecture errors, including the equivalent vector and quaternion template specializations |
| Standard functions `bind`, `bind_front`, `bind_back`, `async`, `endl`, `system` and C `::system` | Includes taking the function's address |
| Direct inclusion of `<iostream>` | `-Wioj-iostream` |
| References to `std::cerr` | `-Wioj-cerr` |
| References to `std::cout` | `-Wioj-cout` |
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

**Approved exceptions.** For data members, put one diagnostic push before the class or struct (including its template declaration) and pop after its closing semicolon. For other approvals, wrap the smallest approved declaration or statement. Ignore only the warning names approved for that scope and guard the pragmas with `#ifdef IOJ_NATIVE_POLICY_ACTIVE` in shared code. Search for `clang diagnostic ignored "-Wioj-` to review approvals.

To check a subsystem without building it, run `coj policy --scope simulation --build-dir out/build/win-x64-clangcl-debug/clang-tidy`. [Audit database setup](clang-tidy.md) · [Rebuild Clang](../tools/llvm/README.md) · [Plugin architecture](../tools/llvm/policy/ARCHITECTURE.md)
