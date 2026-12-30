#include "string_enum_parser.h"

#include "lowering_context.h"
#include <ioj/ascii.h>
#include <ioj/frame_array.h>
#include <ioj/strings.h>

#include <lispb/cpp/binary_operator.h>
#include <lispb/cpp/cpp_ir_builder.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/cpp/function_definition.h>
#include <lispb/cpp/node_list_builder.h>
#include <lispb/cpp/standard_types.h>
#include <lispb/cpp/switches.h>
#include <lispb/cpp/unary_operator.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <span>

namespace lispb::cpp::detail {
namespace {

class StringEnumParserLowering : public CppIRBuilder {
    struct EntryView {
        std::string_view key;
        Expr value;
    };
    using Entries = ioj::FrameArray<EntryView>;
    static constexpr std::size_t linear_limit{4};


  public:
    explicit StringEnumParserLowering(CppIR& ir)
        : CppIRBuilder{ir} {}

    auto lower_string_enum_parser(StandardTypes const& standard,
                                  std::string_view const function_name,
                                  std::string_view const enum_type,
                                  std::string_view const parameter_name,
                                  std::span<StringEnumEntry const> const entries,
                                  bool const indexed) -> NodeId {
        auto const input{named(parameter_name)};
        FunctionDefinition const function{
            .name = this->name(function_name),
            .return_type = template_type(standard.optional, {named_type(enum_type)}),
            .parameters = {
                parameter(decorate_type(standard.string_view, "", " const"), parameter_name)},
            .implementation = {.kind = FunctionImplementationKind::body,
                               .body = indexed && entries.size() <= linear_limit
                                         ? indexed_parser_body(standard, input, enum_type, entries)
                                         : parser_body(standard, input, entries)},
            .exception_kind = FunctionExceptionKind::noexcept_,
            .flags = FunctionDefinition::nodiscard_constexpr};
        return add_function(function);
    }

  private:
    auto character_literal(StandardTypes const& standard, unsigned char const character) -> Expr {
        auto const value{static_cast<char>(character)};
        if (ioj::needs_char_literal_escape(value)) {
            return literal(standard.char_, std::format("'\\{}'", value));
        }

        if (ioj::isprint(value)) {
            return literal(standard.char_, std::format("'{}'", value));
        }

        // Keep the byte value positive regardless of whether plain char is signed.
        return literal(intern_type("char32_t"), std::format("U'\\x{:02x}'", character));
    }

    auto common_prefix(std::span<EntryView const> entries) -> std::string_view {
        auto prefix{entries.front().key};

        for (auto const entry : entries) {
            auto const count{std::min(prefix.size(), entry.key.size())};
            std::size_t matched{};

            while (matched < count && prefix[matched] == entry.key[matched]) {
                ++matched;
            }

            prefix = prefix.substr(0, matched);
        }

        return prefix;
    }

    auto comparisons(StandardTypes const& standard,
                     Expr const input,
                     std::span<EntryView const> entries,
                     std::size_t const prefix_size = 0) -> Nodes {
        NodeListBuilder body;
        if (entries.empty()) {
            body.add(expr_stmt(static_cast_expr(standard.void_, input)));
        }

        for (auto const entry : entries) {
            body.add(if_stmt(
                binary(BinaryOperator::Equal, input, string_literal(entry.key.substr(prefix_size))),
                save_nodes({return_stmt(entry.value)})));
        }

        body.add(return_stmt(type_reference(standard.nullopt)));
        return body.build();
    }

    auto length_bucket(StandardTypes const& standard,
                       Expr const input,
                       std::size_t const length,
                       std::span<EntryView const> entries,
                       std::size_t const prefix_size,
                       std::size_t position = 0) -> Nodes {
        if (length == 1) {
            ioj::FrameArray<SwitchCase> cases;

            for (auto const entry : entries) {
                auto const byte{static_cast<unsigned char>(entry.key[prefix_size])};
                cases.push_back(
                    {character_literal(standard, byte), save_nodes({return_stmt(entry.value)})});
            }

            cases.push_back({Expr{}, save_nodes({return_stmt(type_reference(standard.nullopt))})});
            auto const byte{
                static_cast_expr(standard.unsigned_char, subscript(input, literal(0u)))};
            return {switch_stmt(byte, cases.view())};
        }

        if (length == 0 || entries.size() <= linear_limit) {
            return comparisons(standard, input, entries, prefix_size);
        }

        for (; position < length; ++position) {
            auto const character{entries.front().key[prefix_size + position]};

            if (std::ranges::any_of(entries, [&](EntryView const entry) {
                    return entry.key[prefix_size + position] != character;
                })) {
                break;
            }
        }

        if (position == length) {
            return comparisons(standard, input, entries, prefix_size);
        }

        std::map<unsigned char, Entries> characters;

        for (auto const entry : entries) {
            characters[static_cast<unsigned char>(entry.key[prefix_size + position])].push_back(
                entry);
        }

        ioj::FrameArray<SwitchCase> cases;

        for (auto const& [character, group] : characters) {
            cases.push_back(
                {character_literal(standard, character),
                 save_nodes(length_bucket(
                     standard, input, length, group.view(), prefix_size, position + 1))});
        }

        cases.push_back({Expr{}, save_nodes({return_stmt(type_reference(standard.nullopt))})});
        auto const selected_character{
            static_cast_expr(standard.unsigned_char, subscript(input, literal(position)))};
        return {switch_stmt(selected_character, cases.view())};
    }

    auto parser_body(StandardTypes const& standard,
                     Expr const input,
                     std::span<StringEnumEntry const> const entries) -> Nodes {
        Entries all;
        all.reserve(static_cast<std::uint32_t>(entries.size()));

        for (auto const& entry : entries) {
            all.push_back({entry.key, entry.value});
        }

        if (entries.size() <= linear_limit) {
            return comparisons(standard, input, all.view());
        }

        NodeListBuilder body;
        auto const prefix{common_prefix(all.view())};
        auto suffix{input};

        if (!prefix.empty()) {
            body.add(if_stmt(unary(UnaryOperator::LogicalNot,
                                   member_call(input, "starts_with", {string_literal(prefix)})),
                             save_nodes({return_stmt(type_reference(standard.nullopt))})));
            body.add(variable(
                "auto const", "suffix", member_call(input, "substr", {literal(prefix.size())})));
            suffix = named("suffix");
        }

        std::map<std::size_t, Entries> lengths;

        for (auto const entry : all.view()) {
            lengths[entry.key.size() - prefix.size()].push_back(entry);
        }

        ioj::FrameArray<SwitchCase> cases;

        for (auto const& [length, group] : lengths) {
            cases.push_back(
                {literal(length),
                 save_nodes(length_bucket(standard, suffix, length, group.view(), prefix.size()))});
        }

        cases.push_back({Expr{}, save_nodes({return_stmt(type_reference(standard.nullopt))})});
        body.add(switch_stmt(member_call(suffix, "size"), cases.view()));

        return body.build();
    }

    auto indexed_parser_body(StandardTypes const& standard,
                             Expr input,
                             std::string_view enum_type,
                             std::span<StringEnumEntry const> entries) -> Nodes {
        auto const lookup{
            template_id(type_reference(named_type(
                            "ioj::try_parse_enum", NameOrigin::global, {"ioj/parse_enum.h"})),
                        {type_reference(named_type(enum_type))})};
        ioj::FrameArray<Syntax> names;
        names.reserve(static_cast<std::uint32_t>(entries.size()));

        for (auto const& entry : entries) {
            names.push_back(string_literal(entry.key));
        }

        auto const array_type{template_type(
            standard.array,
            {type_reference(standard.string_view), literal(static_cast<int>(names.size()))})};
        return {
            variable(decorate_type(array_type, "", " constexpr"), "names", init_list(names.view())),
            return_stmt(call(lookup, {input, named("names")}))};
    }
};

} // namespace

auto lower_string_enum_parser(LoweringContext& ctx,
                              std::string_view const function_name,
                              std::string_view const enum_type,
                              std::string_view const parameter_name,
                              std::span<StringEnumEntry const> const entries,
                              bool const indexed) -> NodeId {
    return StringEnumParserLowering{ctx.ir}.lower_string_enum_parser(
        ctx.ir.types.standard_types(), function_name, enum_type, parameter_name, entries, indexed);
}

} // namespace lispb::cpp::detail
