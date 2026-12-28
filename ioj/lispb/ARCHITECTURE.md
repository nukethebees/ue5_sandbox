# LispB compiler architecture

LispB compiles schemas into C++ headers and Scheme constructors. Both
outputs use the same validated types.

## Language design principles

- Lispb is a Lisp-1
- Everything in lispb is an expression. The interpreter evaluates all forms and they will be evaluated into an expression. All expressions have types however the `Nil` type (analogous to NaN) is used in places.
- The language also provides special forms. Special forms define their own syntax and evaluation semantics, including which operands are evaluated, when they are evaluated, and the lexical environments in which evaluation occurs.
- Constituent syntax within a special form need not constitute independently evaluable expressions. Examples include parameter declarations, member declarations and binding names.
- Where a special form requires an evaluated value, it must use the ordinary expression evaluator and environment. Special forms must not introduce parallel evaluation or symbol resolution mechanisms.
- A special form may constrain the kinds of values accepted in particular positions, but should not unnecessarily constrain the expressions used to produce those values.
- **Aliases preserve identity.** Only a new type declaration introduces a
  distinct logical type. The suffix in `1u32` and the fundamental binding
  `u32` denote the same canonical `TypeId`.
- **Language validity is independent of exportability.** A value can exist
  without a C++ representation. Check representation support where an export
  needs it. All backends use ordinary expression lookup for type operands.
- **Logical types, physical layouts and C++ representations have separate
  owners.** Mapping `u7` to `std::uint32_t` leaves its logical width at seven
  bits. Member defaults and arguments require exact semantic type equality.
  A `u7` member accepts `1u7` and rejects `1u32`. A distinct authored scalar
  with base `u7` requires a value constructed as that scalar.

Exporting the same type more than once to the same backend is intentionally unspecified.

## Compiler pipeline

```mermaid
flowchart TD
    Parse["Parse each module"] --> Imports["Read imports and register macros"]
    Imports --> Expand["Expand macros"]
    Expand --> Names["Register declarations and check imports"]
    Names --> Resolve["Resolve all definitions and types, following dependencies on demand"]
    Resolve --> Roots["Evaluate remaining roots once in module and source order"]
    Roots --> Validate["Validate C++ requests and layouts"]
    Validate --> Lower["Lower headers and native S7 readers"]
    Lower --> Render["Render and format C++ headers"]
    Render --> Scheme["Generate Scheme constructors"]
    Scheme --> Files["Check or write output files"]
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
    Args --> Dispatch{"Evaluated head"}
    Dispatch -->|Built-in| Apply{"Operation"}
    Dispatch -->|Type| Type{"Represented TypeId"}
    Type -->|Authored scalar| Scalar["One exact fundamental value in the scalar domain"]
    Type -->|Enum| Enum["One quoted declared name → enumerator identity"]
    Type -->|Ordinary record| Record["Zero, full or explicit subset arity → check supplied member types"]
    Scalar --> Constructed["Known value of the represented type"]
    Enum --> Constructed
    Record --> Constructed
    Apply -->|Configuration call| Config["Return a configuration value"]
    Apply -->|export-cpp| Cpp["Register maps, headers and post fragments"]
    Apply -->|export-s7| S7["Register constructor and reader groups"]
    Cpp --> Completed["Return a completed export value"]
    S7 --> Completed
    Apply -->|Arithmetic call| Check{"At least two operands of the same fundamental numeric type?"}
    Check -->|No| Error["Source diagnostic"]
    Check -->|Yes| Known{"All values known?"}
    Known -->|No| Unknown["Return Unknown without folding"]
    Known -->|Yes| Fold["Fold left and check each step"]
    Fold -->|Division by zero| Error
    Fold -->|Overflow| Fail["Fail fast via ioj::require"]
    Fold -->|Success| Result["Exact operand type and call origin"]
    Unknown --> Result
```

```mermaid
flowchart LR
    Exprs["Exprs indexed by kind and local index"] --> Type["Semantic TypeId"]
    Exprs --> Origin["Producing FormId"]
    Exprs --> Payload["Kind-specific payload when present"]
    Payload -->|"ExprKind::Type"| Represented["Represented TypeId"]
    Payload -->|"ExprKind::ExportConfig"| Config["Built-in operation and storage index"]
    Payload -->|"ExprKind::Record"| Local["Contiguous range of supplied ExprIds"]
    Local -->|Publish| Persistent["Constants · range of constituent ConstantIds"]
    Persistent -->|Materialize in another context| Local
```

Aliases and computed heads use the same application rules. Enum lookup uses
the declared name even when several names share a code or serialization
uses a different spelling. Record arguments support booleans, numbers,
authored scalars and enums. Nested record arguments are unsupported.
Only supplied values are stored. Publication preserves types and origins.

`let`, `quote`, `splice`, `unquote` and `unquote-splicing` use direct syntax.
Built-in functions are compile-time values. A function has no C++
representation and cannot serve as a member initializer or an exported type.

`Nil` marks the absence of a semantic type for strings, syntax, type values,
built-in functions and export configurations. Equality of two `Nil` IDs never
establishes language compatibility. A type operand must have kind `ExprKind::Type` before the
consumer reads its represented `TypeId` from the payload. `Unknown` has a
valid non-Nil type and no value payload.

Arithmetic preserves integer width and signedness or floating-point format
at every step. A concrete zero divisor produces a source diagnostic during
folding. An out-of-range integer or non-finite floating result fails immediately.

## Declaration evaluation

The interpreter visits definitions and types in module and source order,
even when unused. It resolves dependencies on demand, so declarations can
refer to types and values defined later.

Export effects follow actual evaluation order. A dependency can register
requests before its caller. Reading a cached declaration returns its value
without replaying those effects.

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

## Ordinary record defaults

```mermaid
flowchart TD
    Member["Resolve member type"] --> Default{"Explicit default?"}
    Default -->|No| Inherit{"Type admits its default?"}
    Inherit -->|No| Error["Reject declaration, even if unused"]
    Inherit -->|Yes| Inherited["Inherited"]
    Default -->|Yes| Eval["Evaluate in the current environment"]
    Eval -->|Quoted uninitialised symbol| Omit["Uninitialised"]
    Eval -->|Other| Exact{"Known value of the member type?"}
    Exact -->|No| Error
    Exact -->|Yes| Publish["Explicit · publish and store ConstantId"]
```

Booleans inherit false and numbers inherit zero. Integer domains may admit
zero through a named code. Enums need a declared zero code. Enum arrays
use the element default and records use their own member policies. A type
excluding zero remains legal with an explicit value or `'uninitialised`.
Uninitialised storage must be written before reading. Raw C++ fragments
cannot supply member values.

Every ordinary record accepts zero arguments or one per member in order.
Empty records accept only zero. A single optional `constructor` lists a
nonempty proper subset in strictly increasing declaration order. `Records`
stores only the selected indices. Omitted members retain their policies.

## Ownership

| Owner | Data |
| --- | --- |
| `Compiler` | Source locations, macro expansion traces and diagnostics until the next compilation |
| `ModuleLookups` | Module bindings and one `ConstantId` per completed declaration |
| `EvalContext` | Local values in `Exprs`, lexical frames, binding columns, active declaration stack and evaluation depth |
| `Interpreter` | Published values in `Constants`, authored logical types in `TypeGraph`, export configurations and requests |

Each top-level declaration visit and remaining root gets a fresh `EvalContext`.
Recursive calls share it by reference. Expressions and unresolved declarations
share a limit of 128 active evaluations. Scope guards restore depth, lexical
frames and the active stack on every exit. Constants retain their source
forms for diagnostics. Numeric fundamentals encode their type in the ID and
need no metadata rows in `TypeGraph`.

Published configurations and completed export results remain available
across contexts for the compilation. Completed results retain their kind,
semantic type and origin. The interpreter discards each remaining root's result.

## Code generation

Authored types enter the graph as their dependencies complete. After evaluation,
the compiler consumes the registered requests. Each C++ definition follows
its dependencies in its owning header.

```mermaid
flowchart TD
    Graph["TypeGraph · members, domains and logical widths"] --> Validate["Validate C++ export requests"]
    Validate --> Cpp["CppExport · C++ type IDs, header owners and post fragments"]
    Validate -->|Integer storage and record alignment| Layouts["TypeLayouts · sizes, alignments and alignment kinds"]
    Graph --> Layouts
    Layouts --> Checks["Check record alignment, packed storage and SOA column layouts"]
    Checks --> Lower["Lower C++ headers"]
    Constants["Constants · explicit member values"] --> Lower
    Lower -->|Record constant| Init{"Supplied members"}
    Init -->|Zero, full or prefix| Braces["Positional braces"]
    Init -->|Subset with gaps| Designated["Designated initializers in member order"]
    Cpp --> Lower
    Graph --> Lower
    Cpp --> Readers["Lower native S7 readers"]
    Graph --> Readers
    S7["S7 exports"] -->|Form, reader dependencies and allow-none| Readers
    Readers --> Render["Render C++ headers"]
    Lower --> Render
    Braces --> Render
    Designated --> Render
    S7 --> Scheme["Scheme constructors"]
    Graph --> Scheme
```

Mappings apply across the compilation. Supply all physical constraints
before resolving dependent layouts. SOA tables flatten nested columns,
share one row capacity and keep addresses stable as they grow.

C++ lowering prefers aggregates and emits no constructors for subsets.
Inherited members use `{}`, uninitialised members omit the initializer and
explicit constants use typed C++ expressions. Mapped types must support
the emitted initialization forms, including equivalent defaults, member
order and any designated names. The compiler cannot verify external C++
definitions. Packed records and tagged unions retain their own layouts.

Scheme constructors and native readers always use all fields in declaration
order, independently of LispB subsets. Readers check structure, input types,
representability, enum membership and scalar domains. Configuration owners
validate game-specific numeric requirements before use.

[Authoring schemas and running the compiler](README.md)
