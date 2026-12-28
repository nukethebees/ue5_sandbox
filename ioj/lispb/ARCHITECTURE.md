# LispB compiler architecture

LispB compiles schemas into C++ headers and Scheme constructors. Both
outputs use the same validated types.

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
    Module -->|Yes| Definition{"Value definition?"}
    Module -->|No| Imported{"Explicitly imported?"}
    Imported -->|Yes| Definition
    Definition -->|Yes| Resolve["Resolve the definition"]
    Definition -->|No| Error["Unbound symbol"]
    Imported -->|No| Builtin{"Built-in name?"}
    Builtin -->|Yes| Function["Return the built-in function"]
    Builtin -->|No| Error
```

The first binding shadows all outer bindings, even when its value cannot be called.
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
    Exprs -->|Publish definition| Constants["Constants owns a copy"]
    Constants -->|Materialize in the current context| Exprs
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

`Nil` marks the absence of a semantic type for strings, syntax, type expressions
and built-in functions. A type expression carries the represented type in its
payload. Ordinary C++ ID equality makes `Nil` equal to itself, but it never
establishes language compatibility. `Unknown` has a valid non-Nil type and
no value payload.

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
    Known -->|Yes| Return["Return the completed result"]
    Known -->|No| Active{"On the active stack?"}
    Active -->|Yes| Cycle["Report the dependency cycle (a → b → a)"]
    Active -->|No| Full{"Depth at 128?"}
    Full -->|Yes| Limit["Report depth limit at declaration"]
    Full -->|No| Build["Increment depth, push declaration and evaluate in a parentless frame"]
    Build -->|Each dependency| Resolve
    Build -->|On exit| Restore["Pop frame and declaration, restore depth"]
    Restore -->|Failure| Error["Propagate diagnostic"]
    Restore -->|Success| Publish["Publish result"]
    Publish --> Return
```

The interpreter collects members locally while it resolves their types.
This keeps each declaration’s members contiguous and in source order.
An implicit tag enum immediately precedes its union in the type graph.

## Ownership

| Owner | Data |
| --- | --- |
| `Compiler` | Source locations, macro expansion traces and diagnostics until the next compilation |
| `ModuleLookups` | Module bindings and the result ID for each completed declaration |
| `EvalContext` | Temporary expressions, lexical frames, parallel name and expression ID columns, active declaration stack and evaluation depth |
| `Interpreter` | Evaluated values in `Constants`, types in `TypeGraph` and export requests |

Each top-level declaration or export owns a unique `EvalContext`.
Recursive calls share it by reference. Expressions and unresolved declarations
share a limit of 128 active evaluations. Scope guards restore depth and the
active stack on every exit. Constants retain their source forms for diagnostics.

## Code generation

Types enter the graph as their dependencies complete. The compiler then
processes exports in source order. It emits each C++ definition once in
its owning header, after any definitions it requires.

- **C++ headers** use a typed intermediate representation to resolve names
  and includes. A mapping lets a schema refer to an existing C++ type.
- **Scheme constructors and native readers** share the same record schema
  and field order.
- **Packed values** use logical widths computed during evaluation. C++
  lowering determines physical size and alignment separately.
- **Tables** flatten nested columns into a structure of arrays. All columns
  share one row capacity and keep stable addresses as the table grows.

[Authoring schemas and running the compiler](README.md)
