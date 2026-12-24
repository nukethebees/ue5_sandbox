#include "cpp_export.h"

#include "cpp_requests.h"
#include "interpreter.h"
#include "property.h"

#include <lispb/cpp/cpp_types.h>
#include <lispb/declaration_names.h>
#include <lispb/diagnostics.h>
#include <lispb/error_or.h>
#include <lispb/fixed_width_integer_types.h>
#include <lispb/form_id.h>
#include <lispb/forms.h>
#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/records.h>
#include <lispb/strings.h>
#include <lispb/syntax_indices.h>
#include <lispb/tagged_unions.h>
#include <lispb/tokens.h>
#include <lispb/type_graph.h>
#include <lispb/type_id.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lispb::cpp {
namespace {
auto cpp_lines(Diagnostics& diagnostics,
               Tokens const& tokens,
               Forms const& forms,
               FormId value,
               LanguageKeyword key) -> ErrorOr<std::vector<StringId>> {
    using Result = ErrorOr<std::vector<StringId>>;

    if (value.kind() != FormKind::RawLiteral) {
        return string_list(diagnostics, tokens, forms, value, key);
    }

    auto const token{forms.token(value)};
    if (tokens.keyword(token) != LanguageKeyword::Cpp) {
        return err<Result>(diagnostics.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms.token_span(tokens, value), key, tokens.tag(diagnostics.strings(), token)));
    }

    auto const text{tokens.text_id(token)};
    if (text == StringId{}) {
        return ok<Result>(std::vector<StringId>{});
    }

    return ok<Result>(std::vector<StringId>{text});
}

auto analyze_namespace(Diagnostics& diagnostics,
                       Tokens const& tokens,
                       Forms const& forms,
                       FormId form,
                       StringId header_path) -> ErrorOr<StringId> {
    using Result = ErrorOr<StringId>;
    auto name{forms.text_id(diagnostics, tokens, form, "namespace")};
    RETURN_IF_ERROR(name);
    if (!name->value) {
        return err<Result>(diagnostics.add<DiagnosticKind::MustNotBeEmpty>(
            forms.token_span(tokens, form),
            std::format("Module '{}' namespace", diagnostics.strings().view(header_path))));
    }
    return name;
}

auto claim_cpp_export(Diagnostics& diagnostics,
                      Tokens const& tokens,
                      Forms const& forms,
                      ModuleId module,
                      FormId form,
                      Interpreter const& interpreter,
                      std::set<TypeId>& assigned) -> ErrorOr<TypeId> {
    using Result = ErrorOr<TypeId>;
    auto type{interpreter.named_type(module, form, Interpreter::TypeUse::export_target)};
    RETURN_IF_ERROR(type);
    if (!assigned.insert(*type).second) {
        return err<Result>(diagnostics.add<DiagnosticKind::DuplicateExport>(
            forms.token_span(tokens, form), "C++", interpreter.graph.name(*type)));
    }
    return type;
}
}

auto analyze_map(Diagnostics& diagnostics,
                 Tokens const& tokens,
                 Forms const& forms,
                 ModuleId module,
                 FormId form,
                 Interpreter const& interpreter,
                 Requests& requests,
                 std::set<TypeId>& assigned) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(diagnostics, tokens, forms, form, LanguageKeyword::Map, 2)};
    RETURN_IF_ERROR(args);
    auto id{
        claim_cpp_export(diagnostics, tokens, forms, module, (*args)[0], interpreter, assigned)};
    RETURN_IF_ERROR(id);
    auto spelling{forms.text_id(diagnostics, tokens, (*args)[1], "C++ spelling")};
    RETURN_IF_ERROR(spelling);

    std::optional<StringId> header;
    for (auto child : args->subspan(2)) {
        if (property_keyword(tokens, forms, child) != LanguageKeyword::Header) {
            return unexpected_child(diagnostics, tokens, forms, child);
        }
        if (header) {
            return duplicate_property(diagnostics, tokens, forms, child);
        }

        ASSIGN_OR_RETURN(header,
                         forms.text_id(diagnostics, tokens, forms.children(child)[1], "header"));
    }

    auto const span{forms.token_span(tokens, form)};
    if (*spelling == StringId{} || header == StringId{}) {
        return diagnostics.add<DiagnosticKind::InvalidExport>(
            span, "C++", interpreter.graph.name(*id));
    }

    requests.mappings.emplace(*id, Mapping{*spelling, header.value_or(StringId{}), span});
    return {};
}

auto analyze_header(Diagnostics& diagnostics,
                    Tokens const& tokens,
                    Forms const& forms,
                    ModuleId module,
                    FormId form,
                    Interpreter const& interpreter,
                    Requests& requests,
                    std::set<TypeId>& assigned) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(diagnostics, tokens, forms, form, LanguageKeyword::Header, 1)};
    RETURN_IF_ERROR(args);
    auto& request{requests.headers.emplace_back()};
    auto& file{request.file};
    ASSIGN_OR_RETURN(file.header, forms.text_id(diagnostics, tokens, args->front(), "header path"));

    auto const append = [&](FormId name) -> DiagnosticId {
        auto binding{
            claim_cpp_export(diagnostics, tokens, forms, module, name, interpreter, assigned)};
        RETURN_IF_ERROR(binding);
        auto const type{*binding};
        if (type.kind() == TypeKind::FloatingPointScalar) {
            return diagnostics.add<DiagnosticKind::InvalidExport>(
                forms.token_span(tokens, name), "C++", interpreter.graph.name(type));
        }

        if (type.kind() == TypeKind::TaggedUnion) {
            request.declarations.push_back(
                interpreter.graph.tagged_unions().tags[type.tagged_union().value()]);
        }
        request.declarations.push_back(type);
        return {};
    };

    auto const span{forms.token_span(tokens, form)};
    KeywordMask seen;
    for (auto child : args->subspan(1)) {
        if (is_leaf(child.kind())) {
            if (file.namespace_name.value) {
                return diagnostics.add<DiagnosticKind::InvalidExport>(span, "C++", "namespace");
            }

            RETURN_IF_ERROR(append(child));
            continue;
        }

        if (forms.head_keyword(tokens, child) == LanguageKeyword::Namespace) {
            auto const body{forms.children(child)};
            if (!request.declarations.empty() || body.size() < 3) {
                return diagnostics.add<DiagnosticKind::InvalidExport>(span, "C++", "namespace");
            }

            ASSIGN_OR_RETURN(file.namespace_name,
                             analyze_namespace(diagnostics, tokens, forms, body[1], file.header));
            for (auto name : body.subspan(2)) {
                RETURN_IF_ERROR(append(name));
            }
            continue;
        }

        auto key{unique_property(diagnostics, tokens, forms, child, seen)};
        RETURN_IF_ERROR(key);
        if (*key != LanguageKeyword::Prelude && *key != LanguageKeyword::Epilogue) {
            return unexpected_child(diagnostics, tokens, forms, child);
        }

        auto& lines{*key == LanguageKeyword::Prelude ? file.prelude_lines : file.epilogue_lines};
        ASSIGN_OR_RETURN(lines,
                         cpp_lines(diagnostics, tokens, forms, forms.children(child)[1], *key));
    }

    if (request.declarations.empty() || !file.header.value) {
        return diagnostics.add<DiagnosticKind::InvalidExport>(span, "C++", "header");
    }

    return {};
}

auto analyze_post(Diagnostics& diagnostics,
                  Tokens const& tokens,
                  Forms const& forms,
                  ModuleId module,
                  FormId form,
                  Interpreter const& interpreter,
                  Requests& requests) -> DiagnosticId {
    using Result = DiagnosticId;

    auto args{operands(diagnostics, tokens, forms, form, LanguageKeyword::Post, 2)};
    RETURN_IF_ERROR(args);
    if (args->size() > 2) {
        return unexpected_child(diagnostics, tokens, forms, (*args)[2]);
    }

    auto target{interpreter.named_type(module, (*args)[0], Interpreter::TypeUse::export_target)};
    RETURN_IF_ERROR(target);
    if (target->kind() != TypeKind::Record && target->kind() != TypeKind::IntegerScalar &&
        target->kind() != TypeKind::TaggedUnion) {
        return diagnostics.add<DiagnosticKind::InvalidExport>(
            forms.token_span(tokens, form), "C++", interpreter.graph.name(*target));
    }

    auto const fragment{(*args)[1]};
    auto const token{forms.token(fragment)};
    if (fragment.kind() != FormKind::RawLiteral || tokens.keyword(token) != LanguageKeyword::Cpp) {
        return diagnostics.add<DiagnosticKind::RequiresACppRawLiteralGot>(
            forms.token_span(tokens, fragment),
            LanguageKeyword::Post,
            tokens.tag(diagnostics.strings(), token));
    }

    requests.post_targets.push_back(*target);
    requests.post_fragments.push_back(tokens.text_id(token));
    return {};
}

auto module_include_path(std::string_view const header) -> std::string {
    std::filesystem::path const file{header};
    auto const path{file.generic_string()};
    constexpr std::string_view prefix{"include/"};

    if (path.starts_with(prefix)) {
        return path.substr(prefix.size());
    }

    if (auto const root{path.rfind("/include/")}; root != std::string::npos) {
        return path.substr(root + 1 + prefix.size());
    }

    return file.filename().generic_string();
}

namespace {
auto compatible_scalar(TypeGraph const& graph, TypeId id, CppTypes const& types, CppTypeId type)
    -> bool {
    auto const name{types.spelling(type)};
    auto const fixed{fixed_width_integer(name)};
    auto const integer{fixed ? fixed->type : types.integer_type(type)};
    if (integer.is_valid()) {
        return id.kind() == TypeKind::IntegerScalar &&
               graph.bit_width(id) <= bit_count(integer.width()) &&
               integer.is_signed() == graph.is_signed_integer(id);
    }

    if (name == "float" || name == "double") {
        auto const format{name == "float" ? FloatingPointFormat::Ieee754Binary32
                                          : FloatingPointFormat::Ieee754Binary64};
        return id.kind() == TypeKind::FloatingPointScalar &&
               graph.floating_point_format(id) == format;
    }

    return name != "bool" && name != "char" && name != "void";
}
}

auto storage_bits(std::uint32_t bits) -> std::uint32_t {
    return bits <= 8 ? 8 : bits <= 16 ? 16 : bits <= 32 ? 32 : 64;
}

auto CppExport::representation(TypeId id) const -> Representation {
    auto const& rows{representations[id.kind()]};
    auto const row{metadata_row(id)};
    assert(row < rows.size());
    return rows[row];
}

auto CppExport::packed_owner(TypeGraph const& graph, TypeId type) const -> bool {
    return owner(type) != HeaderId{} &&
           (type.kind() == TypeKind::TaggedUnion || type.kind() == TypeKind::IntegerScalar ||
            (type.kind() == TypeKind::Record && graph.records().packed[type.record().value()]));
}

auto CppExport::lower_type(CppTypes& types, TypeId id, HeaderId owner) const -> CppTypeId {
    auto const rep{representation(id)};
    if (rep.type == CppTypeId{}) {
        return {};
    }

    auto type{types.reference(rep.type)};
    if (rep.header != HeaderId{} && owner != rep.header) {
        auto const dependency{headers[rep.header.value].include_path};
        type = types.with_dependencies(type, std::span{&dependency, 1});
    }

    return type;
}

auto CppExport::resolve(Diagnostics& diagnostics,
                        TypeGraph const& graph,
                        Requests requests,
                        CppTypes& types) -> DiagnosticId {
    auto& strings{types.strings()};
    auto text = [&](StringId name) { return std::string{strings.view(name)}; };

    post_targets = std::move(requests.post_targets);
    post_fragments = std::move(requests.post_fragments);

    auto const kind_count{representations.size()};
    for (std::size_t i{}; i < kind_count; ++i) {
        auto const kind{static_cast<TypeKind>(i)};
        representations[kind].resize(graph.count(kind));
    }

    assert(!representations[TypeKind::Boolean].empty());
    representations[TypeKind::Boolean][0] = {types.std.bool_, {}};

    for (auto const& [id, mapping] : requests.mappings) {
        auto const name{text(mapping.spelling)};
        std::vector<StringId> includes;
        if (mapping.header.value) {
            includes.push_back(mapping.header);
        }

        auto const type{types.intern(name, includes)};
        if (!compatible_scalar(graph, id, types, type)) {
            return diagnostics.add<DiagnosticKind::ConflictingScalarDescriptionsForCppType>(
                mapping.span, name);
        }

        auto const row{metadata_row(id)};
        assert(row < representations[id.kind()].size());
        representations[id.kind()][row] = {type, {}};
    }

    auto const header_count{requests.headers.size()};
    assert(header_count <= std::numeric_limits<std::uint32_t>::max());
    headers.reserve(header_count);
    for (auto& request : requests.headers) {
        HeaderId const group{static_cast<std::uint32_t>(headers.size())};
        auto& header{headers.emplace_back()};
        header.file = std::move(request.file);
        header.declarations = std::move(request.declarations);
        header.include_path = strings.intern(module_include_path(text(header.file.header)));
        auto const scope{header.file.namespace_name};
        for (auto id : header.declarations) {
            auto name{pascal_case(text(graph.name(id)))};
            if (scope.value) {
                name = std::format("{}::{}", text(scope), name);
            }

            auto const row{metadata_row(id)};
            assert(row < representations[id.kind()].size());
            representations[id.kind()][row] = {types.intern(name), group};
        }
    }

    for (auto target : post_targets) {
        if (owner(target) == HeaderId{}) {
            return diagnostics.add<DiagnosticKind::MissingCppOwner>(
                {}, text(graph.name(target)), "post");
        }
    }

    return {};
}
}
