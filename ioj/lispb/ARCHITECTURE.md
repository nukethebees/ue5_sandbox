# LispB compiler architecture

LispB compiles schemas into C++ headers and Scheme constructors. Both
outputs use the same validated types.

## Language design principles

- **Types are first-class values.** Fundamental types are ordinary outermost
  bindings. Authored type declarations also produce values. Both follow the
  usual rules for `let`, `define`, imports, shadowing and forward references.
- **Type operands are expressions.** Evaluate each operand once and require
  a type value. The consumer checks any further requirements, such as an enum
  index. Declaration names, property keys and structural clauses remain syntax.
- **Aliases preserve identity.** Only a new type declaration introduces a
  distinct logical type. The suffix in `1u32` and the fundamental binding
  `u32` denote the same canonical `TypeId`.
- **Language validity is independent of exportability.** A value can exist
  without a C++ representation. Check representation support where an export
  needs it. All backends use ordinary expression lookup for type operands.
- **Logical types, physical layouts and C++ representations have separate
  owners.** Mapping `u7` to `std::uint32_t` leaves its logical width at seven
  bits. Numeric initializers must match the underlying fundamental type
  exactly. A `u7` member accepts `1u7` and rejects `1u32`.

## Compiler pipeline

```mermaid
flowchart TD
    Parse["Parse each module"] --> Imports["Read imports and register macros"]
    Imports --> Expand["Expand macros"]
    Expand --> Names["Register declarations and check imports"]
    Names --> Evaluate["Evaluate definitions and types"]
    Evaluate --> Bind["Bind exports in source order"]
    Bind --> Cpp["Lower and render C++ headers"]
    Bind --> Scheme["Generate Scheme constructors"]
    Cpp --> Files["Check or write output files"]
    Scheme --> Files
```

Each source file defines a module. Macro expansion preserves each token’s
origin.

Macro expansion is structural and deliberately unaware of lexical scopes
and binding syntax. A binding whose name matches a macro can be expanded
as a macro invocation. Authors are responsible for avoiding unintended
expansion.

## Expression lookup

```mermaid
flowchart TD
    Symbol["Expression symbol"] --> Current["Start at the last lexical frame"]
    Current --> Frame{"Frame exists?"}
    Frame -->|Yes| Search{"Name in visible range, searched backwards?"}
    Search -->|Yes| Value["Return the stored expression ID"]
    Search -->|No| Parent["Follow the lexical parent"]
    Parent --> Frame
    Frame -->|No| Module{"Declared in the token’s module?"}
    Module -->|Yes| Binding{"Kind of binding?"}
    Module -->|No| Imported{"Explicitly imported?"}
    Imported -->|Yes| Binding
    Binding -->|Definition or type declaration| Resolve["Resolve to ConstantId"]
    Resolve --> Local["Materialize the value in the current Exprs"]
    Binding -->|Macro| Error["Unbound symbol"]
    Imported -->|No| Builtin{"Outermost binding?"}
    Builtin -->|Yes| Outer["Return the fundamental type or built-in function"]
    Builtin -->|No| Error
```

The first binding shadows all outer bindings, even when its value cannot
serve as a type or function.
A `let` pushes a child frame with an empty visible range. It evaluates
initializers in source order, then exposes all bindings to the single body.
Popping the frame truncates both binding columns. The result expression
remains in the evaluation context.

## Expressions and arithmetic

```mermaid
flowchart TD
    List["Nonempty list"] --> Special{"Direct special form?"}
    Special -->|Yes| Syntax["Handle syntax"]
    Special -->|No| Head["Evaluate head"]
    Head --> Args["Evaluate arguments left to right"]
    Args --> Exprs["Exprs indexed by kind and local index"]
    Exprs --> Type["Semantic TypeId"]
    Exprs --> Origin["Producing FormId"]
    Exprs --> Payload["Kind-specific payload when present"]
    Payload -->|"ExprKind::Type"| Represented["Represented TypeId"]
    Type -->|Arithmetic call| Check{"At least two operands of the same fundamental numeric type?"}
    Check -->|No| Error["Source diagnostic"]
    Check -->|Yes| Known{"All values known?"}
    Known -->|No| Unknown["Return Unknown without folding"]
    Known -->|Yes| Fold["Fold left and check each step"]
    Fold -->|Division by zero| Error
    Fold -->|Overflow| Fail["Fail fast via ioj::require"]
    Fold -->|Success| Result["Exact operand type and call origin"]
    Unknown --> Result
```

`let`, `quote`, `splice`, `unquote` and `unquote-splicing` use direct syntax.
Arithmetic functions are compile-time values. A function has no C++
representation and cannot serve as a member initializer or an exported type.

`Nil` marks the absence of a semantic type for strings, syntax, type values
and built-in functions. Equality of two `Nil` IDs never establishes language
compatibility. A type operand must have kind `ExprKind::Type` before the
consumer reads its represented `TypeId` from the payload. `Unknown` has a
valid non-Nil type and no value payload.

Arithmetic preserves integer width and signedness or floating-point format
at every step. A concrete zero divisor produces a source diagnostic during
folding. An out-of-range integer or non-finite floating result fails immediately.

## Declaration evaluation

The interpreter visits definitions and types in module and source order,
even when unused. It resolves dependencies on demand, so declarations can
refer to types and values defined later.

```mermaid
flowchart TD
    Resolve["Resolve a declaration"] --> Known{"Already published?"}
    Known -->|Yes| Return["Return the cached ConstantId"]
    Known -->|No| Active{"On the active stack?"}
    Active -->|Yes| Cycle["Report the dependency cycle (a → b → a)"]
    Active -->|No| Full{"Depth at 128?"}
    Full -->|Yes| Limit["Report depth limit at declaration"]
    Full -->|No| Build["Increment depth, push declaration and evaluate in a parentless frame"]
    Build -->|Each dependency| Resolve
    Build -->|Definition| Value["Exprs · local value"]
    Build -->|Authored type| Type["Add the declaration to TypeGraph"]
    Type -->|Wrap the TypeId as a type value| Value
    Value -->|Copy value and origin| Publish["Constants · published value"]
    Publish -->|ConstantId| Cache["ModuleLookups · cache completed declaration"]
    Cache --> Return
    Build -->|Failure| Error["Propagate diagnostic without publishing"]
```

The interpreter collects members locally while it resolves their types.
This keeps each declaration’s members contiguous and in source order.
An implicit tag enum immediately precedes its union in the type graph.

## Ownership

| Owner | Data |
| --- | --- |
| `Compiler` | Source locations, macro expansion traces and diagnostics until the next compilation |
| `ModuleLookups` | Module bindings and one `ConstantId` per completed declaration |
| `EvalContext` | Local values in `Exprs`, lexical frames, binding columns, active declaration stack and evaluation depth |
| `Interpreter` | Published values in `Constants`, authored logical types in `TypeGraph` and export requests |

Each top-level declaration or export owns a unique `EvalContext`.
Recursive calls share it by reference. Expressions and unresolved declarations
share a limit of 128 active evaluations. Scope guards restore depth, lexical
frames and the active stack on every exit. Constants retain their source
forms for diagnostics. Numeric fundamentals encode their type in the ID and
need no metadata rows in `TypeGraph`.

## Code generation

Authored types enter the graph as their dependencies complete. The compiler then
processes exports in source order. It emits each C++ definition once in
its owning header, after any definitions it requires.

```mermaid
flowchart TD
    Graph["TypeGraph · members, domains and logical widths"] --> Validate["Validate C++ export requests"]
    Validate --> Cpp["CppExport · C++ type IDs, header owners and post fragments"]
    Validate -->|Integer storage and record alignment| Layouts["TypeLayouts · sizes, alignments and alignment kinds"]
    Graph --> Layouts
    Layouts --> Checks["Check record alignment, packed storage and SOA column layouts"]
    Checks --> Lower["Lower C++ headers"]
    Cpp --> Lower
    Graph --> Lower
    Cpp --> Readers["Native S7 readers"]
    Graph --> Readers
    S7["S7 exports"] -->|Field rules and bounds| Readers
    S7 --> Scheme["Scheme constructors"]
    Graph --> Scheme
```

Mappings apply across the compilation. Supply all physical constraints
before resolving dependent layouts. SOA tables flatten nested columns,
share one row capacity and keep addresses stable as they grow.
Scheme constructors and native readers share the same field order.

[Authoring schemas and running the compiler](README.md)
