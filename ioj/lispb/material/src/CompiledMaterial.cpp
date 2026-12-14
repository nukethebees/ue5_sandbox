#include <material_gen/CompiledMaterial.h>

#include <ioj/expected.h>

#include <lispb/indices.h>
#include <lispb/language_keyword.h>
#include <lispb/strings.h>
#include <material_gen/CustomInputs.h>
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

CompiledMaterial::CompiledMaterial()
    : material{strings} {}

CompiledMaterial::CompiledMaterial(CompiledMaterial&& other) noexcept
    : strings{std::move(other.strings)}
    , source_path{other.source_path}
    , source_hash{other.source_hash}
    , material{std::move(other.material)} {
    material.strings = &strings;
}

auto CompiledMaterial::operator=(CompiledMaterial&& other) noexcept -> CompiledMaterial& {
    strings = std::move(other.strings);
    source_path = other.source_path;
    source_hash = other.source_hash;
    material = std::move(other.material);
    material.strings = &strings;
    return *this;
}

namespace {

inline constexpr std::array<std::uint8_t, 8> artifact_magic{'S', 'B', 'X', 'M', 'A', 'T', 'I', 'R'};
inline constexpr std::size_t maximum_string_size{16 * 1024 * 1024};
inline constexpr std::size_t maximum_collection_size{1024 * 1024};

class Writer {
  public:
    explicit Writer(lispb::Strings const& strings)
        : strings_{strings} {}
    void write_u8(std::uint8_t const value) { bytes_.push_back(value); }
    void write_u16(std::uint16_t const value) {
        write_u8(static_cast<std::uint8_t>(value));
        write_u8(static_cast<std::uint8_t>(value >> 8));
    }
    void write_keyword(lispb::LanguageKeyword const value) {
        write_u16(static_cast<std::uint16_t>(value));
    }
    void write_u32(std::uint32_t const value) {
        for (unsigned shift{}; shift < 32; shift += 8) {
            write_u8(static_cast<std::uint8_t>(value >> shift));
        }
    }
    void write_u64(std::uint64_t const value) {
        for (unsigned shift{}; shift < 64; shift += 8) {
            write_u8(static_cast<std::uint8_t>(value >> shift));
        }
    }
    void write_size(std::size_t const value) { write_u64(static_cast<std::uint64_t>(value)); }
    void write_double(double const value) { write_u64(std::bit_cast<std::uint64_t>(value)); }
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
    explicit Reader(std::span<std::uint8_t const> const bytes, MaterialIR& material)
        : bytes_{bytes}
        , material_{material} {}

    auto read_u8() -> MaterialResult<std::uint8_t> {
        if (offset_ == bytes_.size()) {
            return ioj::err<MaterialResult<std::uint8_t>>("unexpected end of artifact");
        }
        return bytes_[offset_++];
    }
    auto read_u16() -> MaterialResult<std::uint16_t> {
        auto low{read_u8()};
        if (!low) {
            return ioj::err<MaterialResult<std::uint16_t>>(std::move(low.error()));
        }
        auto high{read_u8()};
        if (!high) {
            return ioj::err<MaterialResult<std::uint16_t>>(std::move(high.error()));
        }
        return static_cast<std::uint16_t>(*low | (static_cast<std::uint16_t>(*high) << 8));
    }
    auto read_keyword(bool (*allowed)(lispb::LanguageKeyword) noexcept = nullptr,
                      std::string_view const error = "invalid material keyword")
        -> MaterialResult<lispb::LanguageKeyword> {
        auto value{read_u16()};
        if (!value) {
            return ioj::err<MaterialResult<lispb::LanguageKeyword>>(std::move(value.error()));
        }
        auto const keyword{static_cast<lispb::LanguageKeyword>(*value)};
        if (allowed && !allowed(keyword)) {
            return ioj::err<MaterialResult<lispb::LanguageKeyword>>(error);
        }
        return keyword;
    }
    auto read_bool() -> MaterialResult<bool> {
        auto value{read_u8()};
        if (!value) {
            return ioj::err<MaterialResult<bool>>(std::move(value.error()));
        }
        if (*value > 1) {
            return ioj::err<MaterialResult<bool>>("malformed compiled material settings");
        }
        return *value != 0;
    }
    auto read_u32() -> MaterialResult<std::uint32_t> {
        std::uint32_t value{};
        for (unsigned shift{}; shift < 32; shift += 8) {
            auto byte{read_u8()};
            if (!byte) {
                return ioj::err<MaterialResult<std::uint32_t>>(std::move(byte.error()));
            }
            value |= static_cast<std::uint32_t>(*byte) << shift;
        }
        return value;
    }
    auto read_u64() -> MaterialResult<std::uint64_t> {
        std::uint64_t value{};
        for (unsigned shift{}; shift < 64; shift += 8) {
            auto byte{read_u8()};
            if (!byte) {
                return ioj::err<MaterialResult<std::uint64_t>>(std::move(byte.error()));
            }
            value |= static_cast<std::uint64_t>(*byte) << shift;
        }
        return value;
    }
    auto read_size(std::size_t const maximum = std::numeric_limits<std::size_t>::max())
        -> MaterialResult<std::size_t> {
        auto value{read_u64()};
        if (!value) {
            return ioj::err<MaterialResult<std::size_t>>(std::move(value.error()));
        }
        if (*value > maximum || *value > std::numeric_limits<std::size_t>::max()) {
            return ioj::err<MaterialResult<std::size_t>>(
                "artifact value exceeds its supported size");
        }
        return static_cast<std::size_t>(*value);
    }
    auto read_double() -> MaterialResult<double> {
        auto value{read_u64()};
        if (!value) {
            return ioj::err<MaterialResult<double>>(std::move(value.error()));
        }
        return std::bit_cast<double>(*value);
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
    auto read_string() -> MaterialResult<lispb::StringId> {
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
        return material_.intern(value);
    }
    auto read_span() -> MaterialResult<SourceSpan> {
        auto line{read_size(std::numeric_limits<std::uint32_t>::max())};
        if (!line) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(line.error()));
        }
        auto column{read_size(std::numeric_limits<std::uint32_t>::max())};
        if (!column) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(column.error()));
        }
        auto path{read_string()};
        if (!path) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(path.error()));
        }
        auto expansion{read_string()};
        if (!expansion) {
            return ioj::err<MaterialResult<SourceSpan>>(std::move(expansion.error()));
        }
        return ioj::ok<MaterialResult<SourceSpan>>(static_cast<std::uint32_t>(*line),
                                                   static_cast<std::uint32_t>(*column),
                                                   *path,
                                                   *expansion);
    }
    auto read_handle() -> MaterialResult<NodeHandle> {
        auto index{read_size(invalid_node_index)};
        if (!index) {
            return ioj::err<MaterialResult<NodeHandle>>(std::move(index.error()));
        }
        return ioj::ok<MaterialResult<NodeHandle>>(static_cast<std::uint32_t>(*index));
    }
    auto remaining() const -> std::size_t { return bytes_.size() - offset_; }
  private:
    std::span<std::uint8_t const> bytes_;
    MaterialIR& material_;
    std::size_t offset_{};
};

auto valid_source_hash(std::string_view const hash) -> bool {
    return hash.size() == 64 && std::ranges::all_of(hash, [](unsigned char const value) {
               return std::isxdigit(value);
           });
}

void write_input_declarations(Writer& writer, Nodes const& nodes, NodeHandle node) {
    for (auto const input : nodes.custom_inputs(node)) {
        writer.write_string(nodes.input_declarations.name[input.value]);
        writer.write_keyword(nodes.input_declarations.type[input.value]);
    }
}

auto read_input_declarations(Reader& reader, CustomInputs& declarations, std::size_t count)
    -> MaterialResult<std::vector<CustomInputId>> {
    using Result = MaterialResult<std::vector<CustomInputId>>;

    std::vector<CustomInputId> inputs;
    inputs.reserve(count);
    for (std::size_t index{}; index < count; ++index) {
        auto name{reader.read_string()};
        if (!name) {
            return ioj::err<Result>(std::move(name.error()));
        }
        auto type{reader.read_keyword()};
        if (!type) {
            return ioj::err<Result>(std::move(type.error()));
        }
        inputs.push_back(declarations.append(*name, *type));
    }
    return inputs;
}

void write_node(Writer& writer, Nodes const& nodes, NodeHandle node) {
    auto const kind{nodes.kind(node)};
    auto const type{nodes.type(node)};
    auto const inputs{nodes.inputs(node)};
    writer.write_u8(static_cast<std::uint8_t>(kind));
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
            writer.write_u32(nodes.coordinate_index(node));
            break;
        case NodeKind::per_instance_custom_data:
            writer.write_u32(nodes.instance_data_index(node));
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

auto read_node(Reader& reader, Nodes& nodes) -> MaterialResult<void> {
    using Result = MaterialResult<void>;

    auto kind{reader.read_u8()};
    if (!kind) {
        return ioj::err<Result>(std::move(kind.error()));
    }
    if (*kind > static_cast<std::uint8_t>(NodeKind::vertex_color)) {
        return ioj::err<Result>("invalid material node header");
    }
    auto type{reader.read_keyword(lispb::is_material_value_type, "invalid material value type")};
    if (!type) {
        return ioj::err<Result>(std::move(type.error()));
    }
    auto input_count{reader.read_size(maximum_collection_size)};
    if (!input_count) {
        return ioj::err<Result>(std::move(input_count.error()));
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
    auto span{reader.read_span()};
    if (!span) {
        return ioj::err<Result>(std::move(span.error()));
    }

    auto const node_kind{static_cast<NodeKind>(*kind)};
    switch (node_kind) {
        case NodeKind::constant: {
            std::array<double, 4> values{};
            auto const components{std::span{values}.first(component_count(*type))};
            auto result{reader.read_components(components)};
            if (!result) {
                return ioj::err<Result>(std::move(result.error()));
            }
            nodes.add_constant(*type, *span, inputs, components);
            break;
        }
        case NodeKind::parameter: {
            auto index{reader.read_size(maximum_collection_size)};
            if (!index) {
                return ioj::err<Result>(std::move(index.error()));
            }
            auto sampler{lispb::LanguageKeyword::linear_color};
            if (*type == lispb::LanguageKeyword::texture) {
                auto stored{reader.read_keyword(lispb::is_material_sampler,
                                                "invalid texture sampler type")};
                if (!stored) {
                    return ioj::err<Result>(std::move(stored.error()));
                }
                sampler = *stored;
            }
            nodes.add_parameter(
                *type, *span, inputs, ParameterId{static_cast<std::uint32_t>(*index)}, sampler);
            break;
        }
        case NodeKind::texture_coordinate: {
            auto coordinate{reader.read_u32()};
            if (!coordinate) {
                return ioj::err<Result>(std::move(coordinate.error()));
            }
            nodes.add_texture_coordinate(*type, *span, inputs, *coordinate);
            break;
        }
        case NodeKind::per_instance_custom_data: {
            auto index{reader.read_u32()};
            if (!index) {
                return ioj::err<Result>(std::move(index.error()));
            }
            nodes.add_per_instance_custom_data(*type, *span, inputs, *index);
            break;
        }
        case NodeKind::sample: {
            auto sampler{
                reader.read_keyword(lispb::is_material_sampler, "invalid texture sampler type")};
            if (!sampler) {
                return ioj::err<Result>(std::move(sampler.error()));
            }
            nodes.add_sample(*type, *span, inputs, *sampler);
            break;
        }
        case NodeKind::custom: {
            auto description{reader.read_string()};
            if (!description) {
                return ioj::err<Result>(std::move(description.error()));
            }
            auto code{reader.read_string()};
            if (!code) {
                return ioj::err<Result>(std::move(code.error()));
            }
            auto declarations{
                read_input_declarations(reader, nodes.input_declarations, *input_count)};
            if (!declarations) {
                return ioj::err<Result>(std::move(declarations.error()));
            }
            nodes.add_custom(*type, *span, inputs, *description, *code, *declarations);
            break;
        }
        case NodeKind::texture_object: {
            auto path{reader.read_string()};
            if (!path) {
                return ioj::err<Result>(std::move(path.error()));
            }
            auto sampler{
                reader.read_keyword(lispb::is_material_sampler, "invalid texture sampler type")};
            if (!sampler) {
                return ioj::err<Result>(std::move(sampler.error()));
            }
            nodes.add_texture_object(*type, *span, inputs, *path, *sampler);
            break;
        }
        case NodeKind::component_mask: {
            auto mask{reader.read_string()};
            if (!mask) {
                return ioj::err<Result>(std::move(mask.error()));
            }
            nodes.add_component_mask(*type, *span, inputs, *mask);
            break;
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
            nodes.add_transform_position(*type, *span, inputs, *source, *destination);
            break;
        }
        case NodeKind::scene_texture: {
            auto texture{reader.read_keyword()};
            if (!texture) {
                return ioj::err<Result>(std::move(texture.error()));
            }
            nodes.add_scene_texture(*type, *span, inputs, *texture);
            break;
        }
        case NodeKind::shader_call: {
            auto path{reader.read_string()};
            if (!path) {
                return ioj::err<Result>(std::move(path.error()));
            }
            auto function{reader.read_string()};
            if (!function) {
                return ioj::err<Result>(std::move(function.error()));
            }
            auto declarations{
                read_input_declarations(reader, nodes.input_declarations, *input_count)};
            if (!declarations) {
                return ioj::err<Result>(std::move(declarations.error()));
            }
            nodes.add_shader_call(*type, *span, inputs, *path, *function, *declarations);
            break;
        }
        default:
            nodes.add(node_kind, *type, *span, inputs);
            break;
    }
    return {};
}

}

auto serialize(MaterialIR const& material,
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
    Writer writer{*material.strings};
    for (auto const byte : artifact_magic) {
        writer.write_u8(byte);
    }
    writer.write_u32(compiled_material_version);
    writer.write_string(source_path);
    writer.write_string(source_hash);
    writer.write_string(material.settings.name);
    writer.write_string(material.settings.package_path);
    writer.write_keyword(material.settings.domain);
    writer.write_keyword(material.settings.blend_mode);
    writer.write_keyword(material.settings.shading_model);
    writer.write_u8(material.settings.flags.two_sided() ? 1 : 0);
    writer.write_u8(material.settings.flags.disable_depth_test() ? 1 : 0);
    writer.write_u8(material.settings.flags.used_with_instanced_static_meshes() ? 1 : 0);
    writer.write_u8(material.settings.flags.used_with_particle_sprites() ? 1 : 0);
    writer.write_u8(material.settings.flags.adopt_existing() ? 1 : 0);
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

    CompiledMaterial compiled;
    Reader reader{bytes, compiled.material};
    for (auto const expected : artifact_magic) {
        auto actual{reader.read_u8()};
        if (!actual) {
            return ioj::err<Result>(std::move(actual.error()));
        }
        if (*actual != expected) {
            return ioj::err<Result>("not a MaterialGen compiled artifact");
        }
    }
    auto version{reader.read_u32()};
    if (!version) {
        return ioj::err<Result>(std::move(version.error()));
    }
    if (*version != compiled_material_version) {
        return ioj::err<Result>("unsupported MaterialGen artifact version");
    }

    auto source_path{reader.read_string()};
    if (!source_path) {
        return ioj::err<Result>(std::move(source_path.error()));
    }
    if (compiled.material.text(*source_path).empty()) {
        return ioj::err<Result>("invalid compiled material source metadata");
    }
    auto source_hash{reader.read_string()};
    if (!source_hash) {
        return ioj::err<Result>(std::move(source_hash.error()));
    }
    if (!valid_source_hash(compiled.material.text(*source_hash))) {
        return ioj::err<Result>("invalid compiled material source metadata");
    }
    compiled.source_path = *source_path;
    compiled.source_hash = *source_hash;

    auto name{reader.read_string()};
    if (!name) {
        return ioj::err<Result>(std::move(name.error()));
    }
    auto package_path{reader.read_string()};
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
    auto two_sided{reader.read_bool()};
    if (!two_sided) {
        return ioj::err<Result>(std::move(two_sided.error()));
    }
    auto disable_depth_test{reader.read_bool()};
    if (!disable_depth_test) {
        return ioj::err<Result>(std::move(disable_depth_test.error()));
    }
    auto used_with_instances{reader.read_bool()};
    if (!used_with_instances) {
        return ioj::err<Result>(std::move(used_with_instances.error()));
    }
    auto used_with_particle_sprites{reader.read_bool()};
    if (!used_with_particle_sprites) {
        return ioj::err<Result>(std::move(used_with_particle_sprites.error()));
    }
    auto adopt_existing{reader.read_bool()};
    if (!adopt_existing) {
        return ioj::err<Result>(std::move(adopt_existing.error()));
    }
    auto opacity_mask_clip_value{reader.read_double()};
    if (!opacity_mask_clip_value) {
        return ioj::err<Result>(std::move(opacity_mask_clip_value.error()));
    }
    compiled.material.settings = {.name = *name,
                                  .package_path = *package_path,
                                  .domain = *domain,
                                  .blend_mode = *blend_mode,
                                  .shading_model = *shading_model,
                                  .flags = MaterialFlags{*two_sided,
                                                         *disable_depth_test,
                                                         *used_with_instances,
                                                         *used_with_particle_sprites,
                                                         *adopt_existing},
                                  .opacity_mask_clip_value = *opacity_mask_clip_value};

    auto parameter_count{reader.read_size(maximum_collection_size)};
    if (!parameter_count) {
        return ioj::err<Result>(std::move(parameter_count.error()));
    }
    for (std::size_t index{}; index < *parameter_count; ++index) {
        auto parameter_name{reader.read_string()};
        if (!parameter_name) {
            return ioj::err<Result>(std::move(parameter_name.error()));
        }
        auto type{
            reader.read_keyword(lispb::is_material_value_type, "invalid material value type")};
        if (!type) {
            return ioj::err<Result>(std::move(type.error()));
        }
        auto node{reader.read_handle()};
        if (!node) {
            return ioj::err<Result>(std::move(node.error()));
        }
        auto span{reader.read_span()};
        if (!span) {
            return ioj::err<Result>(std::move(span.error()));
        }
        std::array<double, 4> defaults{};
        lispb::StringId texture_path{};
        auto sampler{lispb::LanguageKeyword::linear_color};
        if (*type == lispb::LanguageKeyword::texture) {
            auto texture_sampler{
                reader.read_keyword(lispb::is_material_sampler, "invalid texture sampler type")};
            if (!texture_sampler) {
                return ioj::err<Result>(std::move(texture_sampler.error()));
            }
            auto path{reader.read_string()};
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
        compiled.material.parameters.append(
            *parameter_name, *type, texture_path, sampler, *node, *span, defaults);
    }

    auto node_count{reader.read_size(maximum_collection_size)};
    if (!node_count) {
        return ioj::err<Result>(std::move(node_count.error()));
    }
    for (std::size_t index{}; index < *node_count; ++index) {
        auto node{read_node(reader, compiled.material.nodes)};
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
        auto span{reader.read_span()};
        if (!span) {
            return ioj::err<Result>(std::move(span.error()));
        }
        compiled.material.outputs.append(*kind, *node, *span);
    }

    auto dependency_count{reader.read_size(maximum_collection_size)};
    if (!dependency_count) {
        return ioj::err<Result>(std::move(dependency_count.error()));
    }
    compiled.material.texture_dependencies.reserve(*dependency_count);
    for (std::size_t index{}; index < *dependency_count; ++index) {
        auto dependency{reader.read_string()};
        if (!dependency) {
            return ioj::err<Result>(std::move(dependency.error()));
        }
        compiled.material.texture_dependencies.push_back(*dependency);
    }
    if (reader.remaining() != 0) {
        return ioj::err<Result>("compiled material artifact has trailing data");
    }
    if (auto result{validate(compiled.material)}; !result) {
        return ioj::err<Result>(
            std::format("compiled material contains invalid IR: {}", result.error().message));
    }
    return compiled;
}

}
