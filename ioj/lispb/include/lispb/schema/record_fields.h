#pragma once

#include <lispb/error_or.h>
#include <lispb/indices.h>
#include <lispb/schema/declarations/declaration_handle.h>
#include <lispb/schema/declarations/indices.h>
#include <lispb/schema/declarations/module_handle.h>
#include <lispb/schema/declarations/schema_initializer.h>
#include <lispb/schema/indices.h>
#include <lispb/schema/semantic_range.h>

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace lispb {
struct RecordGroup;
struct TypeRegistry;
}

namespace lispb::schema {

class TypeGraph;

struct RecordFieldPath {
    // Empty for a direct field. Otherwise the leaf is accessed through this packed member.
    lispb::ChildOccurrenceId storage;
    lispb::ChildOccurrenceId member;
    lispb::ModuleHandle module;
};

struct Accessor {
    lispb::ChildOccurrenceId member;
    EnumeratorId enumerator;
    std::size_t position;
    SemanticRange placements{};
};
struct AccessorGroup {
    ResolvedOccurrenceId enumeration;
    std::vector<Accessor> fields;
};
struct GroupFieldPath : RecordFieldPath {
    std::string accessor;
    TypeId logical_type;
};
struct ResolvedGroup {
    std::string view;
    std::string const_view;
    std::string unpack;
    std::vector<GroupFieldPath> fields;
};

struct RecordFields {
    std::vector<ResolvedGroup> groups;
    std::set<StringId> direct;
    std::vector<RecordFieldPath> ordered;
    std::map<StringId, std::size_t> by_name;
    std::map<TypeId, AccessorGroup> accessors;
    auto find(StringId name) const -> std::optional<RecordFieldPath> {
        auto it{by_name.find(name)};
        if (it == by_name.end()) {
            return std::nullopt;
        }
        return ordered[it->second];
    }
};
enum class ArgumentKind : std::uint8_t { excluded, required, optional };

struct RecordArgument : RecordFieldPath {
    SchemaInitializer default_value;
    ArgumentKind kind{};
    std::string key;
    std::uint8_t allows_none{};
    std::uint8_t requires_construction{};
    std::uint8_t checked{};
    std::uint8_t direct{};
};

struct ReaderInclude {
    StringId header;
    enum class Kind : std::uint8_t { custom, generated } kind;
};
struct ReaderRequirements {
    std::vector<ReaderInclude> includes;
    std::vector<std::size_t> checked;
    std::uint8_t projected{};
    std::uint8_t construct{};
    std::uint8_t allows_none{};
    auto needs_reader() const -> bool { return construct || allows_none || !checked.empty(); }
};
auto resolve_record_arguments(ReaderRequirements& reader,
                              Diagnostics& diagnostics,
                              TypeGraph const& graph,
                              TypeRegistry const& types,
                              RecordFields const& fields,
                              DeclarationHandle record) -> ErrorOr<std::vector<RecordArgument>>;

auto record_fields(Diagnostics& diagnostics,
                   TypeGraph const& graph,
                   lispb::ModuleHandle module,
                   lispb::DeclarationHandle record) -> ErrorOr<RecordFields>;
auto record_group_fields(Diagnostics& diagnostics,
                         TypeGraph const& graph,
                         RecordFields const& fields,
                         lispb::RecordGroup const& group) -> ErrorOr<std::vector<GroupFieldPath>>;

}
