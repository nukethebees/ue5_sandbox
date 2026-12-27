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

Each source file defines a module. Name lookup checks local declarations
first, then explicit imports. Macro expansion preserves each token’s
origin so names resolve in the correct module.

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
    Active -->|No| Build["Push and evaluate"]
    Build -->|Each dependency| Resolve
    Build -->|Dependencies complete| Finish["Validate and store the result"]
    Finish --> Publish["Pop and publish once"]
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
| `EvalContext` | Temporary expressions and the active declaration stack |
| `Interpreter` | Evaluated values in `Constants`, types in `TypeGraph` and export requests |

Each top-level declaration or export gets a fresh `EvalContext`.
Recursive calls share it. Constants retain their source forms so
diagnostics can point to the original expression.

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
