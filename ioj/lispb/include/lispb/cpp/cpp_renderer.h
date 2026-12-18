#pragma once

#include <ioj/index_span.h>

#include <lispb/cpp/expr.h>
#include <lispb/cpp/indices.h>
#include <lispb/cpp/integer_type.h>
#include <lispb/cpp/name_origin.h>
#include <lispb/cpp/node_id.h>
#include <lispb/cpp/render_context.h>
#include <lispb/cpp/render_state.h>
#include <lispb/cpp/resolved_name.h>
#include <lispb/cpp/syntax.h>
#include <lispb/cpp/template_id.h>
#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/signed_magnitude.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace lispb::cpp {
class CppIR;

// Consume completed C++ IR, build its lookup environments, then emit source text.
class CppRenderer {
  public:
    static constexpr std::string_view default_indent{"    "};

    CppRenderer(CppIR const& ir,
                Diagnostics& diagnostics,
                std::string_view indent_text = default_indent);
    // Reset lookup state for each entry point; the same renderer can emit multiple files.
    auto render(Expr expr, RenderContext const& ctx = {}) -> ErrorOr<std::string>;
    auto render(Syntax syntax, RenderContext const& ctx = {}) -> ErrorOr<std::string>;
    auto render(NodeId node, RenderContext const& ctx = {}) -> ErrorOr<std::string>;
    auto render(CppFileId file) -> ErrorOr<std::string>;
    auto render_nodes(std::span<NodeId const> values, RenderContext const& ctx, int newlines)
        -> ErrorOr<std::string>;

  private:
    enum class IntegerEmission : std::uint8_t { preserve_type, initializer, conversion };
    struct IntegerConstant {
        SignedMagnitude number;
        IntegerType type;
    };

    /* **************************************** */
    // Formatting
    /* **************************************** */
    void append_indent(std::string& output, RenderContext const& ctx) const;
    void
        append_indented(std::string& output, std::string_view text, RenderContext const& ctx) const;
    auto in_record_scope(EnvironmentId environment) const -> bool;

    /* **************************************** */
    // Types and environments
    /* **************************************** */
    auto append_type(std::string& output, CppTypeId type, RenderContext const& ctx) -> DiagnosticId;
    auto resolve_name(std::span<StringId const> components,
                      NameOrigin origin,
                      EnvironmentId environment) -> ErrorOr<ResolvedName>;
    auto alias_scope(SymbolBinding alias) -> ErrorOr<EnvironmentId>;
    auto append_name(std::string& output, std::span<StringId const> components, NameOrigin origin)
        -> DiagnosticId;
    auto declaration_name(Syntax syntax) -> StringId;
    void declare_name(EnvironmentId environment, Syntax syntax, CppDeclarationId declaration);

    auto collect_environment(EnvironmentId environment,
                             std::span<NodeId const> children,
                             bool bindings_known = false) -> DiagnosticId;
    void collect_template_parameters(EnvironmentId environment, TemplateId declaration);
    auto block_environment(std::span<NodeId const> children,
                           EnvironmentKind kind = EnvironmentKind::block) -> ErrorOr<EnvironmentId>;
    auto record_environment(std::string_view owner) -> ErrorOr<EnvironmentId>;
    auto initialize_environments(std::span<NodeId const> children) -> DiagnosticId;
    auto type_symbol(CppTypeId type, EnvironmentId environment) -> ErrorOr<SymbolBinding>;
    auto value_symbol(Syntax value) -> ErrorOr<SymbolBinding>;

    auto declaration_destination(SymbolBinding symbol) -> ErrorOr<TypeDestination>;
    auto destination_type(CppTypeId type, EnvironmentId environment) -> ErrorOr<TypeDestination>;
    auto value_destination(Expr value) -> ErrorOr<TypeDestination>;

    /* **************************************** */
    // Expressions and declarations
    /* **************************************** */
    auto expression(Expr expr, RenderContext const& ctx) -> ErrorOr<std::string>;
    auto expression(Syntax syntax, RenderContext const& ctx) -> ErrorOr<std::string>;
    auto expr_precedence(Syntax syntax) -> int;
    auto append_arguments(std::string& output, RenderContext const& ctx, ioj::IndexSpan range)
        -> DiagnosticId;
    auto append_expr(std::string& output,
                     Syntax syntax,
                     RenderContext const& ctx,
                     int minimum = 0,
                     bool equal = false) -> DiagnosticId;
    auto expr_precedence(Expr expr) -> int;

    auto integer_constant(Expr value) const -> std::optional<IntegerConstant>;
    auto is_numeric_initializer(Syntax value) const -> bool;
    auto brace_integer_type(CppTypeId type, EnvironmentId scope) -> ErrorOr<IntegerType>;
    auto append_integer_constant(std::string& output,
                                 IntegerConstant value,
                                 IntegerEmission emission,
                                 TypeDestination destination,
                                 RenderContext const& ctx) -> ErrorOr<bool>;

    auto append_initializer(std::string& output,
                            Syntax value,
                            CppTypeId destination,
                            RenderContext const& ctx,
                            int minimum = 0) -> DiagnosticId;
    auto append_initializer_list(std::string& output,
                                 ioj::IndexSpan elements,
                                 TypeDestination destination,
                                 RenderContext const& ctx,
                                 bool followed_by_semicolon = false) -> DiagnosticId;
    auto append_wrapped_initializer(std::string& output,
                                    Syntax value,
                                    TypeDestination destination,
                                    RenderContext const& ctx,
                                    bool followed_by_semicolon) -> DiagnosticId;
    auto append_braced_list(std::string& output,
                            std::span<Syntax const> values,
                            RenderContext const& ctx,
                            bool followed_by_semicolon,
                            auto append_element) -> DiagnosticId;
    auto append_initializer(std::string& output,
                            Syntax value,
                            TypeDestination destination,
                            RenderContext const& ctx,
                            int minimum = 0) -> DiagnosticId;
    auto append_conditional_initializer(std::string& output,
                                        Expr value,
                                        CppTypeId destination,
                                        RenderContext const& ctx,
                                        int minimum) -> ErrorOr<bool>;
    auto call_destinations(Syntax callee, ioj::IndexSpan arguments)
        -> ErrorOr<std::vector<TypeDestination>>;
    auto aggregate_members(TypeDestination type) -> ErrorOr<std::vector<SymbolBinding>>;
    auto append_expr(std::string& output,
                     Expr expr,
                     RenderContext const& ctx,
                     int minimum = 0,
                     bool equal = false) -> DiagnosticId;

    auto append_template(std::string& output,
                         TemplateId declaration,
                         RenderContext const& ctx,
                         bool keyword = true) -> DiagnosticId;
    auto append_parameters(std::string& output,
                           std::span<FunctionParameterId const> parameters,
                           RenderContext const& ctx,
                           bool defaults) -> DiagnosticId;
    auto signature(std::uint32_t function_index,
                   RenderContext const& ctx,
                   EnvironmentId& environment) -> ErrorOr<std::string>;

    auto append_node(std::string& output, NodeId node, RenderContext const& ctx) -> DiagnosticId;
    auto append_nodes(std::string& output,
                      std::span<NodeId const> values,
                      RenderContext const& ctx,
                      int newlines) -> DiagnosticId;

    CppIR const& ir_;
    Diagnostics& diagnostics_;
    RenderState state_;
    std::string_view indent_text_;
};
}
