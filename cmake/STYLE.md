# CMake style

- Declare targets first; list their files with `target_sources`.
- Put `PUBLIC`, `PRIVATE`, and `INTERFACE` on their own lines, with arguments indented beneath them.
- Use multiline calls for source, dependency, and option lists; put the closing parenthesis on its own line.
- Name repeated or long paths with local variables. Keep output layouts consistent with Unreal consumers.
- Extract repeated command sequences into small functions with explicit parameters. Keep short argument lists local to their callers.
- Prefer target-scoped settings and explicit usage requirements. Put shared requirements on interface targets.
- Modify targets by their real names and link through namespaced aliases. Omit direct links already covered by transitive requirements.
- Use lowercase lists for options and definitions shared by targets and individual sources.
- Keep benchmark and test target setup in their own subdirectories.

## Conditions

- Use ordinary branches for decisions known at configure time. The root requires Clang 24+ for C++ and matching C and C++ frontends. Use `IOJ_IS_CLANG_CL` to select frontend flags.
- Name shared generator expression predicates with a lowercase `genex_` prefix. Combine configurations in one expression such as `$<CONFIG:Release,RelWithDebInfo>`.
- Choose language guards based on all consumers, including transitive ones. Use `genex_cxx` to exclude C and RC from C++ settings and `genex_rc` for resource-only settings. Omit redundant guards on private settings for single-language targets.
