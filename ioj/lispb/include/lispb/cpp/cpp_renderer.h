#pragma once

#include <ioj/index_span.h>
#include <ioj/string_storage.h>

#include <lispb/cpp/cpp_file_definition.h>
#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/integer_type.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/render_context.h>
#include <lispb/cpp/render_state.h>
#include <lispb/cpp/resolved_name.h>
#include <lispb/cpp/syntax.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace lispb::cpp {
class CppIR;

// Consume completed C++ IR, build its lookup environments, then emit source text.
class CppRenderer {
  public:
    CppRenderer(CppIR const& ir, Diagnostics& diagnostics);
    auto render(CppFileDefinition const& file) -> ErrorOr<ioj::IndexSpan>;
    auto output() noexcept -> ioj::StringStorage& { return output_; }

  private:
    enum class IntegerEmission : std::uint8_t { preserve_type, initializer, conversion };
    struct IntegerConstant {
        SignedMagnitude number;
        IntegerType type;
    };

    /* **************************************** */
    // Types and environments
    /* **************************************** */
    auto append_type(CppTypeId type, RenderContext const& ctx) -> DiagnosticId;
    auto resolve_name(std::span<StringId const> components,
                      NameOrigin origin,
                      EnvironmentId environment) -> ErrorOr<ResolvedName>;
    auto alias_scope(SymbolBinding alias) -> ErrorOr<EnvironmentId>;
    auto append_name(std::span<StringId const> components, NameOrigin origin) -> DiagnosticId;
    auto declaration_name(Syntax syntax) -> StringId;
    void declare_name(EnvironmentId environment, Syntax syntax, CppDeclarationId declaration);

    auto collect_environment(EnvironmentId environment,
                             std::span<NodeId const> children,
                             bool bindings_known = false) -> DiagnosticId;
    auto block_environment(std::span<NodeId const> children,
                           EnvironmentKind kind = EnvironmentKind::block) -> ErrorOr<EnvironmentId>;
    auto initialize_environments(std::span<NodeId const> children) -> DiagnosticId;
    auto type_symbol(CppTypeId type, EnvironmentId environment) -> ErrorOr<SymbolBinding>;
    auto value_symbol(Syntax value) -> ErrorOr<SymbolBinding>;

    auto declaration_destination(SymbolBinding symbol) -> ErrorOr<TypeDestination>;
    auto destination_type(CppTypeId type, EnvironmentId environment) -> ErrorOr<TypeDestination>;
    auto value_destination(Expr value) -> ErrorOr<TypeDestination>;

    /* **************************************** */
    // Expressions and declarations
    /* **************************************** */
    auto expr_precedence(Syntax syntax) -> int;
    auto append_arguments(RenderContext const& ctx, ioj::IndexSpan range, int minimum)
        -> DiagnosticId;
    auto append_expr(Syntax syntax, RenderContext const& ctx, int minimum = 0, bool equal = false)
        -> DiagnosticId;
    auto expr_precedence(Expr expr) -> int;

    auto integer_constant(Expr value) const -> std::optional<IntegerConstant>;
    auto brace_integer_type(CppTypeId type, EnvironmentId scope) -> ErrorOr<IntegerType>;
    auto append_integer_constant(IntegerConstant value,
                                 IntegerEmission emission,
                                 TypeDestination destination,
                                 RenderContext const& ctx) -> ErrorOr<bool>;

    auto append_initializer(Syntax value,
                            CppTypeId destination,
                            RenderContext const& ctx,
                            int minimum = 0) -> DiagnosticId;
    auto append_initializer_list(ioj::IndexSpan elements,
                                 TypeDestination destination,
                                 RenderContext const& ctx) -> DiagnosticId;
    auto append_wrapped_initializer(Syntax value,
                                    TypeDestination destination,
                                    RenderContext const& ctx) -> DiagnosticId;
    auto append_initializer(Syntax value,
                            TypeDestination destination,
                            RenderContext const& ctx,
                            int minimum = 0) -> DiagnosticId;
    auto call_destinations(Syntax callee, ioj::IndexSpan arguments)
        -> ErrorOr<std::vector<TypeDestination>>;
    auto aggregate_members(TypeDestination type) -> ErrorOr<std::vector<SymbolBinding>>;
    auto append_expr(Expr expr, RenderContext const& ctx, int minimum = 0, bool equal = false)
        -> DiagnosticId;

    auto append_parameters(std::span<FunctionParameterId const> parameters,
                           RenderContext const& ctx) -> DiagnosticId;
    auto append_signature(std::uint32_t function_index, RenderContext const& ctx)
        -> ErrorOr<EnvironmentId>;

    auto append_node(NodeId node, RenderContext const& ctx) -> DiagnosticId;
    auto append_nodes(std::span<NodeId const> values, RenderContext const& ctx) -> DiagnosticId;

    CppIR const& ir_;
    Diagnostics& diagnostics_;
    RenderState state_;
    ioj::StringStorage output_;
};
}
