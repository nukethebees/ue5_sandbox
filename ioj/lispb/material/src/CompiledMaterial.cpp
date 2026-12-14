#include <material_gen/CompiledMaterial.h>

#include <ioj/expected.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/Indices.h>
#include <material_gen/material_type_rules.h>
#include <material_gen/MaterialFlags.h>
#include <material_gen/MaterialIR.h>
#include <material_gen/NodeKind.h>
#include <material_gen/Nodes.h>
#include <material_gen/OutputNodes.h>
#include <material_gen/Parameters.h>
#include <material_gen/SourceSpan.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace material_synth {

CompiledMaterial::CompiledMaterial(lispb::Strings strings,
                                   lispb::StringId source_path,
                                   lispb::StringId source_hash,
                                   ValidatedMaterial material)
    : strings_{std::move(strings)}
    , source_path_{source_path}
    , source_hash_{source_hash}
    , material_{std::move(material)} {}

namespace {

inline constexpr std::array<std::uint8_t, 8> artifact_magic{'S', 'B', 'X', 'M', 'A', 'T', 'I', 'R'};
inline constexpr std::size_t maximum_string_size{16 * 1024 * 1024};
inline constexpr std::size_t maximum_collection_size{1024 * 1024};

class Writer {
  public:
    explicit Writer(lispb::Strings const& strings)
        : strings_{strings} {}
    template <std::unsigned_integral T>
    void write_integer(T value) {
        for (std::size_t index{}; index < sizeof(T); ++index) {
            bytes_.push_back(static_cast<std::uint8_t>(value >> (index * 8)));
        }
    }
    void write_keyword(lispb::LanguageKeyword value) {
        write_integer(static_cast<std::uint16_t>(value));
    }
    void write_size(std::size_t value) { write_integer(static_cast<std::uint64_t>(value)); }
    void write_double(double value) { write_integer(std::bit_cast<std::uint64_t>(value)); }
    void write_string(std::string_view const value) {
        write_size(value.size());
        bytes_.insert(bytes_.end(), value.begin(), value.end());
    }
    void write_string(lispb::StringId id) { write_string(strings_.view(id)); }
    void write_span(SourceSpan const& span) {
        write_size(span.line);
        write_size(span.column);
        write_string(span.path);
        write_string(span.expansion);
    }
    void write_handle(NodeHandle const handle) { write_size(handle.value); }
    auto finish() && -> std::vector<std::uint8_t> { return std::move(bytes_); }
  private:
    lispb::Strings const& strings_;
    std::vector<std::uint8_t> bytes_;
};

class Reader {
  public:
    explicit Reader(std::span<std::uint8_t const> bytes)
        : bytes_{bytes} {}

    template <std::unsigned_integral T>
    auto read_integer() -> MaterialResult<T> {
        if (remaining() < sizeof(T)) {
            return ioj::err<MaterialResult<T>>("unexpected end of artifact");
        }
        std::uint64_t value{};
        for (std::size_t index{}; index < sizeof(T); ++index) {
            value |= static_cast<std::uint64_t>(bytes_[offset_ + index]) << (index * 8);
        }
        offset_ += sizeof(T);
        return static_cast<T>(value);
    }
    auto read_keyword() -> MaterialResult<lispb::LanguageKeyword> {
        return read_integer<std::uint16_t>().transform(
            [](auto value) { return static_cast<lispb::LanguageKeyword>(value); });
    }
    auto read_flags() -> MaterialResult<MaterialFlags> {
        std::array<bool, 5> flags{};
        for (auto& flag : flags) {
            auto value{read_integer<std::uint8_t>()};
            if (!value) {
                return ioj::err<MaterialResult<MaterialFlags>>(std::move(value.error()));
            }
            if (*value > 1) {
                return ioj::err<MaterialResult<MaterialFlags>>(
                    "malformed compiled material settings");
            }
            flag = *value != 0;
        }
        return ioj::ok<MaterialResult<MaterialFlags>>(
            flags[0], flags[1], flags[2], flags[3], flags[4]);
    }
    auto read_size(std::size_t maximum) -> MaterialResult<std::size_t> {
        auto value{read_integer<std::uint64_t>()};
        if (!value) {
            return ioj::err<MaterialResult<std::size_t>>(std::move(value.error()));
        }
        if (*value > maximum) {
            return ioj::err<MaterialResult<std::size_t>>(
                "artifact value exceeds its supported size");
        }
        return static_cast<std::size_t>(*value);
    }
    auto read_double() -> MaterialResult<double> {
        return read_integer<std::uint64_t>().transform(
            [](auto value) { return std::bit_cast<double>(value); });
    }
    auto read_components(std::span<double> values) -> MaterialResult<void> {
        for (auto& value : values) {
            auto stored{read_double()};
            if (!stored) {
                return ioj::err<MaterialResult<void>>(std::move(stored.error()));
            }
            value = *stored;
        }
        return {};
    }
    auto read_string(lispb::Strings& strings) -> MaterialResult<lispb::StringId> {
        auto size{read_size(maximum_string_size)};
        if (!size) {
            return ioj::err<MaterialResult<lispb::StringId>>(std::move(size.error()));
        }
        if (*size > bytes_.size() - offset_) {
            return ioj::err<MaterialResult<lispb::StringId>>("unexpected end of artifact string");
        }
        auto const* const begin{reinterpret_cast<char const*>(bytes_.data() + offset_)};
        offset_ += *size;
        auto const value{std::string_view{begin, *size}};
        return strings.intern(value);
    }
    auto read_span(lispb::Strings& strings) -> MaterialResult<SourceSpan> {
        auto line{read_size(std::numeric_limits<std::uint32_t>::max())};
        if (!line) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(line.error()));
        }
        auto column{read_size(std::numeric_limits<std::uint32_t>::max())};
        if (!column) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(column.error()));
        }
        auto path{read_string(strings)};
        if (!path) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(path.error()));
        }
        auto expansion{read_string(strings)};
        if (!expansion) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(expansion.error()));
        }
        return ioj::ok<MaterialResult<SourceSpan>>(static_cast<std::uint32_t>(*line),
                                                   static_cast<std::uint32_t>(*column),
                                                   *path,
                                                   *expansion);
    }
    auto read_handle() -> MaterialResult<NodeHandle> {
        return read_size(invalid_node_index).transform([](auto index) {
            return NodeHandle{static_cast<std::uint32_t>(index)};
        });
    }
    auto remaining() const -> std::size_t { return bytes_.size() - offset_; }
  private:
    std::span<std::uint8_t const> bytes_;
    std::size_t offset_{};
};

auto valid_source_hash(std::string_view const hash) -> bool {
    return hash.size() == 64 && std::ranges::all_of(hash, [](unsigned char const value) {
               return std::isxdigit(value);
           });
}

void write_input_declarations(Writer& writer, Nodes const& nodes, NodeHandle node) {
    auto const names{nodes.input_names(node)};
    auto const inputs{nodes.inputs(node)};
    auto const count{names.size()};
    for (std::size_t index{}; index < count; ++index) {
        writer.write_string(names[index]);
        writer.write_keyword(nodes.type(inputs[index]));
    }
}

auto read_input_declarations(Reader& reader,
                             lispb::Strings& strings,
                             std::span<NodeHandle const> inputs)
    -> MaterialResult<std::vector<NamedInput>> {
    using Result = MaterialResult<std::vector<NamedInput>>;

    std::vector<NamedInput> declarations;
    declarations.reserve(inputs.size());
    for (auto const input : inputs) {
        auto name{reader.read_string(strings)};
        if (!name) {
            return ioj::err<Result>(std::move(name.error()));
        }
        auto type{reader.read_keyword()};
        if (!type) {
            return ioj::err<Result>(std::move(type.error()));
        }
        declarations.push_back({*name, *type, input});
    }
    return declarations;
}

void write_node(Writer& writer, Nodes const& nodes, NodeHandle node) {
    auto const kind{nodes.kind(node)};
    auto const type{nodes.type(node)};
    auto const inputs{nodes.inputs(node)};
    writer.write_integer<std::uint8_t>(static_cast<std::uint8_t>(kind));
    writer.write_keyword(type);
    writer.write_size(inputs.size());
    for (auto const input : inputs) {
        writer.write_handle(input);
    }
    writer.write_span(nodes.span(node));

    switch (kind) {
        case NodeKind::constant: {
            auto const count{component_count(type)};
            for (std::size_t component{}; component < count; ++component) {
                writer.write_double(nodes.constant(node, component));
            }
            break;
        }
        case NodeKind::parameter:
            writer.write_size(nodes.parameter(node).value);
            if (type == lispb::LanguageKeyword::texture) {
                writer.write_keyword(nodes.texture_sampler_type(node));
            }
            break;
        case NodeKind::texture_coordinate:
            writer.write_integer<std::uint32_t>(nodes.coordinate_index(node));
            break;
        case NodeKind::per_instance_custom_data:
            writer.write_integer<std::uint32_t>(nodes.instance_data_index(node));
            break;
        case NodeKind::sample:
            writer.write_keyword(nodes.texture_sampler_type(node));
            break;
        case NodeKind::custom:
            writer.write_string(nodes.description(node));
            writer.write_string(nodes.code(node));
            write_input_declarations(writer, nodes, node);
            break;
        case NodeKind::texture_object:
            writer.write_string(nodes.texture_path(node));
            writer.write_keyword(nodes.texture_sampler_type(node));
            break;
        case NodeKind::component_mask:
            writer.write_string(nodes.component_mask(node));
            break;
        case NodeKind::transform_position:
            writer.write_keyword(nodes.source_space(node));
            writer.write_keyword(nodes.destination_space(node));
            break;
        case NodeKind::scene_texture:
            writer.write_keyword(nodes.scene_texture(node));
            break;
        case NodeKind::shader_call:
            writer.write_string(nodes.shader_path(node));
            writer.write_string(nodes.shader_function(node));
            write_input_declarations(writer, nodes, node);
            break;
        default:
            break;
    }
}

auto read_node(Reader& reader, lispb::Strings& strings, Nodes& nodes) -> MaterialResult<void> {
    using Result = MaterialResult<void>;

    auto kind{reader.read_integer<std::uint8_t>()};
    if (!kind) {
        return ioj::err<Result>(std::move(kind.error()));
    }
    if (*kind > static_cast<std::uint8_t>(NodeKind::vertex_color)) {
        return ioj::err<Result>("invalid material node header");
    }
    auto type{reader.read_keyword()};
    if (!type) {
        return ioj::err<Result>(std::move(type.error()));
    }
    auto input_count{reader.read_size(maximum_collection_size)};
    if (!input_count) {
        return ioj::err<Result>(std::move(input_count.error()));
    }

    auto const node_kind{static_cast<NodeKind>(*kind)};
    switch (node_kind) {
        case NodeKind::constant:
        case NodeKind::parameter:
        case NodeKind::texture_coordinate:
        case NodeKind::per_instance_custom_data:
        case NodeKind::texture_object:
        case NodeKind::scene_texture:
            if (*input_count != 0) {
                return ioj::err<Result>("unexpected inputs on material leaf node");
            }
            break;
        case NodeKind::component_mask:
        case NodeKind::transform_position:
            if (*input_count != 1) {
                return ioj::err<Result>("material node requires one input");
            }
            break;
        default:
            break;
    }

    std::vector<NodeHandle> inputs;
    inputs.reserve(*input_count);
    for (std::size_t index{}; index < *input_count; ++index) {
        auto input{reader.read_handle()};
        if (!input) {
            return ioj::err<Result>(std::move(input.error()));
        }
        inputs.push_back(*input);
    }
    auto span{reader.read_span(strings)};
    if (!span) {
        return ioj::err<Result>(std::move(span.error()));
    }

    auto const finish{[&](NodeResult node) -> Result {
        if (!node) {
            return ioj::err<Result>(node.error());
        }
        if (nodes.type(*node) != *type) {
            return ioj::err<Result>("encoded material node type does not match inferred type");
        }
        return {};
    }};

    switch (node_kind) {
        case NodeKind::constant: {
            if (!lispb::is_material_numeric_type(*type)) {
                return ioj::err<Result>("invalid material constant type");
            }
            std::array<double, 4> values{};
            auto const components{std::span{values}.first(component_count(*type))};
            auto result{reader.read_components(components)};
            if (!result) {
                return ioj::err<Result>(std::move(result.error()));
            }
            return finish(nodes.add_constant(*span, components));
        }
        case NodeKind::parameter: {
            auto index{reader.read_size(maximum_collection_size)};
            if (!index) {
                return ioj::err<Result>(std::move(index.error()));
            }
            auto sampler{lispb::LanguageKeyword::linear_color};
            if (*type == lispb::LanguageKeyword::texture) {
                auto stored{reader.read_keyword()};
                if (!stored) {
                    return ioj::err<Result>(std::move(stored.error()));
                }
                sampler = *stored;
            }
            return finish(nodes.add_parameter(
                *type, *span, ParameterId{static_cast<std::uint32_t>(*index)}, sampler));
        }
        case NodeKind::texture_coordinate: {
            auto coordinate{reader.read_integer<std::uint32_t>()};
            if (!coordinate) {
                return ioj::err<Result>(std::move(coordinate.error()));
            }
            return finish(nodes.add_texture_coordinate(*span, *coordinate));
        }
        case NodeKind::per_instance_custom_data: {
            auto index{reader.read_integer<std::uint32_t>()};
            if (!index) {
                return ioj::err<Result>(std::move(index.error()));
            }
            return finish(nodes.add_per_instance_custom_data(*span, *index));
        }
        case NodeKind::sample: {
            auto sampler{reader.read_keyword()};
            if (!sampler) {
                return ioj::err<Result>(std::move(sampler.error()));
            }
            auto const node{nodes.add_expression(node_kind, *span, inputs)};
            if (auto result{finish(node)}; !result) {
                return result;
            }
            if (*sampler != nodes.texture_sampler_type(*node)) {
                return ioj::err<Result>("encoded sample sampler does not match texture sampler");
            }
            return {};
        }
        case NodeKind::custom:
        case NodeKind::shader_call: {
            auto description_or_path{reader.read_string(strings)};
            if (!description_or_path) {
                return ioj::err<Result>(std::move(description_or_path.error()));
            }
            auto code_or_function{reader.read_string(strings)};
            if (!code_or_function) {
                return ioj::err<Result>(std::move(code_or_function.error()));
            }
            auto declarations{read_input_declarations(reader, strings, inputs)};
            if (!declarations) {
                return ioj::err<Result>(std::move(declarations.error()));
            }
            if (node_kind == NodeKind::custom) {
                return finish(nodes.add_custom(
                    strings, *type, *span, *declarations, *description_or_path, *code_or_function));
            }
            return finish(nodes.add_shader_call(
                strings, *type, *span, *declarations, *description_or_path, *code_or_function));
        }
        case NodeKind::texture_object: {
            auto path{reader.read_string(strings)};
            if (!path) {
                return ioj::err<Result>(std::move(path.error()));
            }
            auto sampler{reader.read_keyword()};
            if (!sampler) {
                return ioj::err<Result>(std::move(sampler.error()));
            }
            return finish(nodes.add_texture_object(strings, *span, *path, *sampler));
        }
        case NodeKind::component_mask: {
            auto mask{reader.read_string(strings)};
            if (!mask) {
                return ioj::err<Result>(std::move(mask.error()));
            }
            return finish(nodes.add_component_mask(strings, *span, inputs.front(), *mask));
        }
        case NodeKind::transform_position: {
            auto source{reader.read_keyword()};
            if (!source) {
                return ioj::err<Result>(std::move(source.error()));
            }
            auto destination{reader.read_keyword()};
            if (!destination) {
                return ioj::err<Result>(std::move(destination.error()));
            }
            return finish(
                nodes.add_transform_position(*span, inputs.front(), *source, *destination));
        }
        case NodeKind::scene_texture: {
            auto texture{reader.read_keyword()};
            if (!texture) {
                return ioj::err<Result>(std::move(texture.error()));
            }
            return finish(nodes.add_scene_texture(*span, *texture));
        }
        default:
            return finish(nodes.add_expression(node_kind, *span, inputs));
    }
}

}

auto serialize(ValidatedMaterial const& validated,
               lispb::Strings const& strings,
               std::string_view const source_path,
               std::string_view const source_hash) -> MaterialResult<std::vector<std::uint8_t>> {
    if (source_path.empty()) {
        return ioj::err<MaterialResult<std::vector<std::uint8_t>>>(
            "compiled material source path is empty");
    }
    if (!valid_source_hash(source_hash)) {
        return ioj::err<MaterialResult<std::vector<std::uint8_t>>>(
            "compiled material source hash must be a 64-digit SHA-256 hash");
    }
    auto const& material{validated.get()};
    Writer writer{strings};
    for (auto const byte : artifact_magic) {
        writer.write_integer<std::uint8_t>(byte);
    }
    writer.write_integer<std::uint32_t>(compiled_material_version);
    writer.write_string(source_path);
    writer.write_string(source_hash);
    writer.write_string(material.settings.name);
    writer.write_string(material.settings.package_path);
    writer.write_keyword(material.settings.domain);
    writer.write_keyword(material.settings.blend_mode);
    writer.write_keyword(material.settings.shading_model);
    writer.write_integer<std::uint8_t>(material.settings.flags.two_sided() ? 1 : 0);
    writer.write_integer<std::uint8_t>(material.settings.flags.disable_depth_test() ? 1 : 0);
    writer.write_integer<std::uint8_t>(
        material.settings.flags.used_with_instanced_static_meshes() ? 1 : 0);
    writer.write_integer<std::uint8_t>(material.settings.flags.used_with_particle_sprites() ? 1
                                                                                            : 0);
    writer.write_integer<std::uint8_t>(material.settings.flags.adopt_existing() ? 1 : 0);
    writer.write_double(material.settings.opacity_mask_clip_value);

    auto const& parameters{material.parameters};
    writer.write_size(parameters.size());
    for (auto const parameter : parameters.handles()) {
        auto const index{parameter.value};
        auto const type{parameters.type[index]};
        writer.write_string(parameters.name[index]);
        writer.write_keyword(type);
        writer.write_handle(parameters.node[index]);
        writer.write_span(parameters.span[index]);
        if (type == lispb::LanguageKeyword::texture) {
            writer.write_keyword(parameters.texture_sampler_type[index]);
            writer.write_string(parameters.texture_path[index]);
        } else {
            auto const count{component_count(type)};
            for (std::size_t component{}; component < count; ++component) {
                writer.write_double(parameters.default_values[component][index]);
            }
        }
    }
    writer.write_size(material.nodes.size());
    for (auto const node : material.nodes.handles()) {
        write_node(writer, material.nodes, node);
    }
    writer.write_size(material.outputs.size());
    for (auto const output : material.outputs.handles()) {
        writer.write_keyword(material.outputs.kind[output.value]);
        writer.write_handle(material.outputs.node[output.value]);
        writer.write_span(material.outputs.span[output.value]);
    }
    writer.write_size(material.texture_dependencies.size());
    for (auto const& dependency : material.texture_dependencies) {
        writer.write_string(dependency);
    }
    return std::move(writer).finish();
}

auto deserialize(std::span<std::uint8_t const> const bytes) -> MaterialResult<CompiledMaterial> {
    using Result = MaterialResult<CompiledMaterial>;

    lispb::Strings strings;
    MaterialIR material;
    Reader reader{bytes};
    for (auto const expected : artifact_magic) {
        auto actual{reader.read_integer<std::uint8_t>()};
        if (!actual) {
            return ioj::err<Result>(std::move(actual.error()));
        }
        if (*actual != expected) {
            return ioj::err<Result>("not a MaterialGen compiled artifact");
        }
    }
    auto version{reader.read_integer<std::uint32_t>()};
    if (!version) {
        return ioj::err<Result>(std::move(version.error()));
    }
    if (*version != compiled_material_version) {
        return ioj::err<Result>("unsupported MaterialGen artifact version");
    }

    auto source_path{reader.read_string(strings)};
    if (!source_path) {
        return ioj::err<Result>(std::move(source_path.error()));
    }
    if (strings.view(*source_path).empty()) {
        return ioj::err<Result>("invalid compiled material source metadata");
    }
    auto source_hash{reader.read_string(strings)};
    if (!source_hash) {
        return ioj::err<Result>(std::move(source_hash.error()));
    }
    if (!valid_source_hash(strings.view(*source_hash))) {
        return ioj::err<Result>("invalid compiled material source metadata");
    }

    auto name{reader.read_string(strings)};
    if (!name) {
        return ioj::err<Result>(std::move(name.error()));
    }
    auto package_path{reader.read_string(strings)};
    if (!package_path) {
        return ioj::err<Result>(std::move(package_path.error()));
    }
    auto domain{reader.read_keyword()};
    if (!domain) {
        return ioj::err<Result>(std::move(domain.error()));
    }
    auto blend_mode{reader.read_keyword()};
    if (!blend_mode) {
        return ioj::err<Result>(std::move(blend_mode.error()));
    }
    auto shading_model{reader.read_keyword()};
    if (!shading_model) {
        return ioj::err<Result>(std::move(shading_model.error()));
    }
    auto flags{reader.read_flags()};
    if (!flags) {
        return ioj::err<Result>(std::move(flags.error()));
    }
    auto opacity_mask_clip_value{reader.read_double()};
    if (!opacity_mask_clip_value) {
        return ioj::err<Result>(std::move(opacity_mask_clip_value.error()));
    }
    material.settings = {.name = *name,
                         .package_path = *package_path,
                         .domain = *domain,
                         .blend_mode = *blend_mode,
                         .shading_model = *shading_model,
                         .flags = *flags,
                         .opacity_mask_clip_value = *opacity_mask_clip_value};

    auto parameter_count{reader.read_size(maximum_collection_size)};
    if (!parameter_count) {
        return ioj::err<Result>(std::move(parameter_count.error()));
    }
    for (std::size_t index{}; index < *parameter_count; ++index) {
        auto parameter_name{reader.read_string(strings)};
        if (!parameter_name) {
            return ioj::err<Result>(std::move(parameter_name.error()));
        }
        auto type{reader.read_keyword()};
        if (!type) {
            return ioj::err<Result>(std::move(type.error()));
        }
        if (!lispb::is_material_value_type(*type)) {
            return ioj::err<Result>("invalid material value type");
        }
        auto node{reader.read_handle()};
        if (!node) {
            return ioj::err<Result>(std::move(node.error()));
        }
        auto span{reader.read_span(strings)};
        if (!span) {
            return ioj::err<Result>(std::move(span.error()));
        }
        std::array<double, 4> defaults{};
        lispb::StringId texture_path{};
        auto sampler{lispb::LanguageKeyword::linear_color};
        if (*type == lispb::LanguageKeyword::texture) {
            auto texture_sampler{reader.read_keyword()};
            if (!texture_sampler) {
                return ioj::err<Result>(std::move(texture_sampler.error()));
            }
            auto path{reader.read_string(strings)};
            if (!path) {
                return ioj::err<Result>(std::move(path.error()));
            }
            sampler = *texture_sampler;
            texture_path = *path;
        } else {
            auto result{reader.read_components(std::span{defaults}.first(component_count(*type)))};
            if (!result) {
                return ioj::err<Result>(std::move(result.error()));
            }
        }
        material.parameters.append(
            *parameter_name, *type, texture_path, sampler, *node, *span, defaults);
    }

    auto node_count{reader.read_size(maximum_collection_size)};
    if (!node_count) {
        return ioj::err<Result>(std::move(node_count.error()));
    }
    for (std::size_t index{}; index < *node_count; ++index) {
        auto node{read_node(reader, strings, material.nodes)};
        if (!node) {
            return ioj::err<Result>(std::move(node.error()));
        }
    }

    auto output_count{reader.read_size(maximum_collection_size)};
    if (!output_count) {
        return ioj::err<Result>(std::move(output_count.error()));
    }
    for (std::size_t index{}; index < *output_count; ++index) {
        auto kind{reader.read_keyword()};
        if (!kind) {
            return ioj::err<Result>(std::move(kind.error()));
        }
        auto node{reader.read_handle()};
        if (!node) {
            return ioj::err<Result>(std::move(node.error()));
        }
        auto span{reader.read_span(strings)};
        if (!span) {
            return ioj::err<Result>(std::move(span.error()));
        }
        material.outputs.append(*kind, *node, *span);
    }

    auto dependency_count{reader.read_size(maximum_collection_size)};
    if (!dependency_count) {
        return ioj::err<Result>(std::move(dependency_count.error()));
    }
    material.texture_dependencies.reserve(*dependency_count);
    for (std::size_t index{}; index < *dependency_count; ++index) {
        auto dependency{reader.read_string(strings)};
        if (!dependency) {
            return ioj::err<Result>(std::move(dependency.error()));
        }
        material.texture_dependencies.push_back(*dependency);
    }
    if (reader.remaining() != 0) {
        return ioj::err<Result>("compiled material artifact has trailing data");
    }
    auto validated{ValidatedMaterial::try_make(std::move(material), strings)};
    if (!validated) {
        return ioj::err<Result>(
            std::format("compiled material contains invalid IR: {}", validated.error().message));
    }
    return ioj::ok<Result>(std::move(strings), *source_path, *source_hash, std::move(*validated));
}

}
