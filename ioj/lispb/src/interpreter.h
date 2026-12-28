#pragma once

#include "cpp_requests.h"
#include "s7_exports.h"
#include <ioj/enum_array.h>
#include <ioj/index_span.h>
#include <ioj/linear_map.h>

#include <lispb/builtin_function.h>
#include <lispb/constant_id.h>
#include <lispb/constants.h>
#include <lispb/error_or.h>
#include <lispb/expr_id.h>
#include <lispb/exprs.h>
#include <lispb/form_id.h>
#include <lispb/index.h>
#include <lispb/indices.h>
#include <lispb/initializer.h>
#include <lispb/integer_scalars.h>
#include <lispb/language_keyword.h>
#include <lispb/module_symbol_id.h>
#include <lispb/s7_export_flags.h>
#include <lispb/signed_magnitude.h>
#include <lispb/syntax_indices.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lispb {
class ModuleLookups;
struct Enumerators;
struct RecordMember;

struct LexicalFrame {
    Index<LexicalFrame> parent;
    ioj::IndexSpan bindings;
};

struct EvalContext {
    static constexpr unsigned max_depth{128};

    EvalContext() = default;
    EvalContext(EvalContext const&) = delete;
    EvalContext(EvalContext&&) = delete;
    auto operator=(EvalContext const&) -> EvalContext& = delete;
    auto operator=(EvalContext&&) -> EvalContext& = delete;

    Exprs exprs;
    std::vector<LexicalFrame> frames;
    std::vector<StringId> binding_names;
    std::vector<ExprId> binding_values;
    std::vector<ModuleSymbolId> active;
    unsigned depth{};
};

class Interpreter {
  public:
    Interpreter(Diagnostics& diagnostics,
                Strings& strings,
                Tokens const& tokens,
                Forms const& forms,
                ModuleLookups& module_lookups);

    auto run(std::span<FormSpan const> root_form_spans) -> DiagnosticId;
    auto eval(EvalContext& context, FormId form) -> ErrorOr<ExprId>;

    TypeGraph graph;
    cpp::Requests requests;
    S7Exports exports;

  private:
    using ExportOptions = ioj::EnumArray<bool, BuiltinFunction>;

    struct CppNamespace {
        StringId name;
        std::vector<TypeId> declarations;
    };

    struct CppMap {
        TypeId target;
        cpp::Mapping mapping;
    };

    struct CppPost {
        TypeId target;
        StringId fragment;
    };

    struct S7Field {
        StringId name;
        FormId form;
        std::uint8_t allow_none{};
    };

    struct S7Type {
        TypeId target;
        S7ExportFlags flags;
        std::vector<StringId> includes;
        std::vector<std::uint32_t> allows_none;
    };

    struct S7Group {
        StringId path;
        std::vector<Index<S7Type>> types;
    };

    auto apply(EvalContext& context, FormId form, ExprId head, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;
    auto apply_scalar(EvalContext& context, FormId form, TypeId type, ExprId argument)
        -> ErrorOr<ExprId>;
    auto apply_enum(EvalContext& context, FormId form, TypeId type, ExprId argument)
        -> ErrorOr<ExprId>;
    auto apply_record(EvalContext& context,
                      FormId form,
                      TypeId type,
                      std::span<ExprId const> arguments) -> ErrorOr<ExprId>;
    auto apply_arithmetic(EvalContext& context,
                          FormId form,
                          BuiltinFunction op,
                          std::span<ExprId const> operands) -> ErrorOr<ExprId>;
    static auto lookup_lexical(EvalContext const& context, StringId name) -> std::optional<ExprId>;
    auto lookup_value(EvalContext& context, FormId form) -> ErrorOr<ExprId>;
    auto eval_let(EvalContext& context, FormId form) -> ErrorOr<ExprId>;
    auto resolve_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ConstantId>;
    auto build_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ConstantId>;
    auto eval_symbol(EvalContext& context, ModuleSymbolId id) -> ErrorOr<ExprId>;
    auto integer(EvalContext& context, FormId form, std::string_view purpose)
        -> ErrorOr<SignedMagnitude>;
    auto integer_value(EvalContext const& context, ExprId id, FormId form, std::string_view purpose)
        -> ErrorOr<SignedMagnitude>;
    auto spelling(EvalContext const& context, ExprId id) const -> std::string;
    auto boolean(EvalContext& context, FormId form, std::string_view purpose) -> ErrorOr<bool>;
    auto boolean_value(EvalContext const& context, ExprId id, FormId form, std::string_view purpose)
        -> ErrorOr<bool>;
    auto bounded_integer(EvalContext& context, FormId form, std::string_view purpose)
        -> ErrorOr<int>;
    auto bounded_integer_value(EvalContext const& context,
                               ExprId id,
                               FormId form,
                               std::string_view purpose) -> ErrorOr<int>;

    auto operands(FormId form, LanguageKeyword kind, std::size_t required)
        -> ErrorOr<std::span<FormId const>>;
    auto keyword(FormId form, std::string_view purpose, bool (*allowed)(LanguageKeyword) noexcept)
        -> ErrorOr<LanguageKeyword>;
    auto enum_helpers(FormId list) -> ErrorOr<std::vector<LanguageKeyword>>;
    auto width(EvalContext& context, FormId form, std::string_view purpose) -> ErrorOr<BitWidth>;
    auto identifier_list(FormId form, LanguageKeyword key) -> ErrorOr<std::vector<StringId>>;
    auto evaluate_type(EvalContext& context, FormId form) -> ErrorOr<TypeId>;
    auto type_value(EvalContext const& context, ExprId id, FormId form) -> ErrorOr<TypeId>;

    auto analyze_type(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId>;
    auto analyze_initializer(EvalContext& context, FormId form, TypeId type)
        -> ErrorOr<Initializer>;
    auto analyze_soa(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId>;
    auto analyze_enumerator(EvalContext& context,
                            ModuleSymbolId symbol,
                            FormId form,
                            Enumerators& enumerators) -> DiagnosticId;
    auto analyze_enum_array(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId>;
    auto collect_cases(EvalContext& context, ModuleSymbolId symbol, Enumerators& enumerators)
        -> ErrorOr<FormId>;
    auto analyze_enum(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId>;
    auto analyze_record_member(EvalContext& context,
                               FormId form,
                               bool packed,
                               std::optional<TypeId>& accessor_enum,
                               std::vector<RecordMember>& members) -> DiagnosticId;
    auto analyze_record(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId>;
    auto analyze_integer_code(EvalContext& context, FormId form) -> ErrorOr<NamedCode>;
    auto analyze_integer_scalar(EvalContext& context, ModuleSymbolId symbol) -> ErrorOr<TypeId>;
    auto analyze_floating_point(ModuleSymbolId symbol) -> ErrorOr<TypeId>;

    auto resolve_enum(TypeId id, TypeId owner, std::optional<std::uint8_t> requested_width)
        -> DiagnosticId;
    auto resolve_record(TypeId record) -> DiagnosticId;
    auto analyze_constructor(TypeId record, FormId constructor) -> DiagnosticId;
    auto validate_enum_array(TypeId array) -> DiagnosticId;
    auto resolve_table(TypeId type) -> DiagnosticId;
    auto resolve_width(TypeId type) -> DiagnosticId;

    auto require_operands(FormId form,
                          BuiltinFunction op,
                          std::size_t count,
                          std::size_t required,
                          bool exact = false) -> DiagnosticId;
    auto
        incompatible_operand(EvalContext const& context, BuiltinFunction op, ExprId id, FormId form)
            -> FailureId;
    auto nonempty_string(EvalContext const& context,
                         BuiltinFunction op,
                         ExprId id,
                         FormId form,
                         std::string_view purpose) -> ErrorOr<StringId>;
    auto unique_option(ExportOptions& seen, BuiltinFunction op, FormId form) -> DiagnosticId;
    auto apply_export_option(EvalContext& context,
                             FormId form,
                             BuiltinFunction op,
                             std::span<ExprId const> arguments) -> ErrorOr<ExprId>;
    auto apply_export_lines(EvalContext& context,
                            FormId form,
                            BuiltinFunction op,
                            std::span<ExprId const> arguments) -> ErrorOr<ExprId>;

    auto cpp_fragment(EvalContext const& context, BuiltinFunction op, ExprId id, FormId form)
        -> ErrorOr<StringId>;
    auto append_cpp_declaration(EvalContext const& context,
                                ExprId id,
                                FormId form,
                                std::vector<TypeId>& declarations) -> DiagnosticId;
    auto apply_namespace(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;
    auto apply_header(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;
    auto apply_map(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;
    auto apply_post(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;

    auto apply_export_cpp(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;

    auto validate_enum_array_keys(TypeId enumeration) -> DiagnosticId;
    auto apply_s7_field(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;
    auto resolve_s7_field(S7Type& type, S7Field const& field) -> DiagnosticId;
    auto s7_target(EvalContext const& context, ExprId id, FormId form) -> ErrorOr<TypeId>;
    auto apply_s7_type(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;
    auto apply_s7_group(EvalContext& context,
                        FormId form,
                        BuiltinFunction op,
                        std::span<ExprId const> arguments) -> ErrorOr<ExprId>;
    auto apply_export_s7(EvalContext& context, FormId form, std::span<ExprId const> arguments)
        -> ErrorOr<ExprId>;

    Diagnostics& diagnostics_;
    Strings& strings_;
    Tokens const& tokens_;
    Forms const& forms_;
    ModuleLookups& module_lookups_;

    ioj::EnumArray<StringId, BuiltinFunction> builtin_names_;
    ioj::LinearMap<StringId, TypeId> builtin_types_;
    Constants constants_;
    std::vector<std::vector<StringId>> export_lines_;
    std::vector<CppNamespace> cpp_namespaces_;
    std::vector<cpp::HeaderRequest> cpp_headers_;
    std::vector<CppMap> cpp_maps_;
    std::vector<CppPost> cpp_posts_;
    std::vector<S7ExportFlags> s7_forms_;
    std::vector<S7Field> s7_fields_;
    std::vector<S7Type> s7_types_;
    std::vector<S7Group> s7_groups_;
};
}
