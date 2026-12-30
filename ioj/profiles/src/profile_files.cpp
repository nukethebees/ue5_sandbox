#include <ioj/ascii.h>
#include <ioj/constrained_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/paths.h>
#include <ioj/profiles/profile_class.h>
#include <ioj/profiles/profile_id.h>
#include <ioj/profiles/profile_manager.h>
#include <ioj/profiles/profile_selection.h>
#include <ioj/profiles/timestamp.h>
#include <ioj/profiling/scope.h>
#include <ioj/s7/ast_limits.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/s7/read_mode.h>
#include <ioj/s7/reader.h>
#include <ioj/s7/record_reader.h>
#include <ioj/s7/sources.h>
#include <ioj/s7/writer.h>
#include <ioj/virtual_array.h>

#include <lispb/sexpr_renderer.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <cstdint>
#include <format>
#include <optional>
#include <utility>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace ioj {
auto valid_profile_file_id(std::string_view value) -> bool {
    if (value.empty() || value.size() > 128 || value.back() == ' ' || value.back() == '.' ||
        value.find_first_of("<>:\"/\\|?*") != std::string_view::npos ||
        std::ranges::any_of(
            value, [](unsigned char character) { return character < 32 || character == 127; }) ||
        ioj::equals_ignore_case(value, "selection")) {
        return false;
    }
    auto base{value.substr(0, value.find('.'))};
    base = base.substr(0, base.find_last_not_of(' ') + 1);
    constexpr std::array<std::string_view, 12> devices{"con",
                                                       "prn",
                                                       "aux",
                                                       "nul",
                                                       "conin$",
                                                       "conout$",
                                                       "com\u00b9",
                                                       "com\u00b2",
                                                       "com\u00b3",
                                                       "lpt\u00b9",
                                                       "lpt\u00b2",
                                                       "lpt\u00b3"};
    if (std::ranges::any_of(devices,
                            [&](auto device) { return ioj::equals_ignore_case(base, device); }) ||
        (base.size() == 4 &&
         (ioj::equals_ignore_case(base.substr(0, 3), "com") ||
          ioj::equals_ignore_case(base.substr(0, 3), "lpt")) &&
         base.back() >= '1' && base.back() <= '9')) {
        return false;
    }
    return true;
}
namespace profile_files {
inline constexpr std::uint32_t maximum_file_size{64 * 1024 * 1024};

auto profile_file(FileManager& files, FileId root, std::string_view id) noexcept -> FileId {
    FrameArray<char> buffer;
    FrameArray<char> name;
    return files.register_path(
        paths::join(files.path(root), paths::concat(id, ".bsave", name), buffer));
}

auto backup_file(FileManager& files, FileId primary) noexcept -> FileId {
    FrameArray<char> name;
    return files.register_path(paths::concat(files.path(primary), ".bak", name));
}

auto checksum(std::string_view bytes) -> std::uint32_t {
    std::uint32_t crc{0xffffffffu};
    for (unsigned char const byte : bytes) {
        crc ^= byte;
        for (int bit{}; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) != 0 ? 0xedb88320u : 0u);
        }
    }
    return ~crc;
}
auto failure(std::string_view path, std::string_view operation) -> std::unexpected<std::string> {
    return std::unexpected{std::format("{}: {}", path, operation)};
}
auto failure(std::string_view path, FileError error) -> std::unexpected<std::string> {
    return failure(path, std::format("{} failed (Windows error {})", error.operation, error.code));
}

auto resolve_root(std::string_view input, FrameArray<char>& buffer) noexcept
    -> std::expected<std::string_view, FileError> {
    auto path{absolute_path(input, buffer)};
    if (path && (path->ends_with('/') || path->ends_with('\\'))) {
        *path = paths::parent(*path);
    }
    return path;
}

auto data_error(s7::AstDiagnostics const& errors) -> std::string {
    auto const& first{errors.front()};
    return std::format("{}: {}", first.node_path, first.message);
}
auto validate_score_enums(ProfileClass const& profile) -> std::expected<void, std::string> {
    auto const count{profile.score_records.size()};
    for (std::uint32_t index{}; index < count; ++index) {
        auto const& record{profile.score_records[index]};
        if (!ioj::is_valid(record.team) || !ioj::is_valid(record.outcome)) {
            return std::unexpected{std::format("Score {} contains an invalid enum value", index)};
        }
    }
    return {};
}

template <typename T>
auto read_generation(FileManager const& files,
                     FileId script_root,
                     FileId file,
                     std::string_view id,
                     FrameArray<char>& buffer) -> std::expected<std::optional<T>, std::string> {
    auto const path{files.path(file)};
    auto bytes{files.read(file, buffer, maximum_file_size)};
    if (!bytes) {
        if (is_missing(bytes.error())) {
            return std::nullopt;
        }
        if (bytes.error().code == ERROR_FILE_TOO_LARGE) {
            return failure(path, "Save exceeds file size limit");
        }
        return failure(path, bytes.error());
    }

    auto text{*bytes};
    constexpr std::string_view prefix{"; crc32 "};
    constexpr auto header_size{prefix.size() + 9};
    if (text.size() < header_size || !text.starts_with(prefix) || text[header_size - 1] != '\n') {
        return failure(path, "Invalid integrity header");
    }
    std::uint32_t expected{};
    auto const last{text.data() + header_size - 1};
    auto const [end, ec]{std::from_chars(text.data() + prefix.size(), last, expected, 16)};
    text.remove_prefix(header_size);
    if (ec != std::errc{} || end != last || expected != checksum(text)) {
        return failure(path, "Checksum mismatch");
    }
    s7::Interpreter interpreter{{.script_library_root_utf8 = files.path(script_root)}};
    constexpr char const* export_name{std::same_as<T, ProfileClass> ? "profile" : "selection"};
    s7::S7Sources sources;
    auto ast{interpreter.import_source_ast(sources,
                                           text,
                                           path,
                                           export_name,
                                           {.max_nodes = maximum_file_size,
                                            .max_child_indices = maximum_file_size,
                                            .max_text_bytes = maximum_file_size})};
    if (!ast) {
        return failure(path, data_error(ast.error()));
    }
    auto value{s7::read<T>(*ast, ast->root, "$", s7::ReadMode::Snapshot)};
    if (!value) {
        return failure(path, data_error(value.error()));
    }
    if (value->version != T::current_version) {
        return failure(path, std::format("Unsupported save version {}", value->version));
    }
    if constexpr (std::same_as<T, ProfileClass>) {
        if (value->profile_id.ref() != id) {
            return failure(path, "Profile ID differs from filename");
        }
    } else if (!valid_profile_file_id(value->active_profile_id.ref())) {
        return failure(path, "Invalid selected profile ID");
    }
    return std::move(*value);
}

template <typename T>
auto load_data(FileManager& files, FileId script_root, FileId file, std::string_view id = {})
    -> std::expected<std::optional<T>, std::string> {
    FrameArray<char> buffer;
    auto primary{read_generation<T>(files, script_root, file, id, buffer)};
    if (primary && *primary) {
        return primary;
    }
    auto backup{read_generation<T>(files, script_root, backup_file(files, file), id, buffer)};
    if (backup && *backup) {
        return backup;
    }
    if (!primary) {
        if (!backup) {
            primary.error() += "; " + backup.error();
        }
        return primary;
    }
    return backup;
}

template <typename T>
auto save_data(FileManager& files,
               FileId script_root,
               FileId root,
               FileId file,
               T const& value,
               std::string_view id = {}) -> std::expected<void, std::string> {
    constexpr char const* export_name{std::same_as<T, ProfileClass> ? "profile" : "selection"};
    constexpr auto imports{std::same_as<T, ProfileClass> ? "(profile make-profile) score"
                                                         : "(selection make-selection)"};
    s7::SExprIR ir;
    auto const form{s7::write(ir, value, std::format("make-{}", export_name))};
    auto const data{
        std::format("(import \"Libraries/constructors.scm\" {})\n(export {})\n(define {} {})\n",
                    imports,
                    export_name,
                    export_name,
                    lispb::SExprRenderer{ir}.render(form))};
    auto const bytes{std::format("; crc32 {:08x}\n{}", checksum(data), data)};
    auto const path{files.path(file)};
    if (bytes.size() > maximum_file_size) {
        return failure(path, "Save exceeds file size limit");
    }
    if (auto created{files.create_directories(root)}; !created) {
        return failure(path, created.error());
    }

    FrameArray<char> original;
    auto const backup_id{backup_file(files, file)};
    auto current{read_generation<T>(files, script_root, file, id, original)};
    if (current && *current) {
        auto backed_up{files.write(backup_id, {original.data(), original.size()})};
        if (!backed_up) {
            return failure(files.path(backup_id), backed_up.error());
        }
    } else if (!current) {
        auto backup{read_generation<T>(files, script_root, backup_id, id, original)};
        if (!backup || !*backup) {
            return std::unexpected{std::move(current.error())};
        }
    }
    if (auto written{files.write(file, bytes)}; !written) {
        return failure(path, written.error());
    }
    return {};
}

auto discover_profiles(FileManager& files, FileId root)
    -> std::expected<VirtualArray<std::string>, std::string> {
    DirectoryEntries entries;
    VirtualArray<std::string> ids;
    if (auto result{files.enumerate(root, entries)}; !result) {
        if (is_missing(result.error())) {
            return ids;
        }
        return failure(files.path(root), result.error());
    }

    auto const count{entries.ids.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (entries.attributes[i].directory()) {
            continue;
        }

        auto id{paths::filename(files.path(entries.ids[i]))};
        if (id.ends_with(".bak")) {
            id.remove_suffix(4);
        }
        if (!id.ends_with(".bsave")) {
            continue;
        }
        id.remove_suffix(6);
        if (!valid_profile_file_id(id)) {
            continue;
        }
        ids.emplace_back(id);
    }

    std::ranges::sort(ids);
    auto const duplicates{std::ranges::unique(ids)};
    ids.remove_suffix(static_cast<std::uint32_t>(duplicates.size()));
    return ids;
}

auto read_profile(FileManager& files, FileId root, FileId script_root, std::string const& id)
    -> std::expected<ProfileClass, std::string> {
    auto const file{profile_file(files, root, id)};
    auto data{load_data<ProfileClass>(files, script_root, file, id)};
    if (!data) {
        return std::unexpected{std::move(data.error())};
    }
    if (!*data) {
        return failure(files.path(file), "Profile does not exist");
    }
    return std::move(**data);
}
}

auto ProfileManager::open(std::string_view root, std::string_view script_root)
    -> std::expected<ProfileManager, std::string> {
    IOJ_PROFILE_SCOPE("ProfileManager::open");
    FrameArray<char> saves_buffer;
    auto const path{profile_files::resolve_root(root, saves_buffer)};
    if (!path) {
        return profile_files::failure(root, path.error());
    }

    FrameArray<char> scripts_buffer;
    auto const scripts{profile_files::resolve_root(script_root, scripts_buffer)};
    if (!scripts) {
        return profile_files::failure(script_root, scripts.error());
    }

    FileManager files;
    auto const saves_id{files.register_path(*path)};
    auto const scripts_id{files.register_path(*scripts)};
    auto const selection_id{profile_files::profile_file(files, saves_id, "selection")};
    auto selection{profile_files::load_data<ProfileSelection>(files, scripts_id, selection_id)};
    if (!selection) {
        return std::unexpected{std::move(selection.error())};
    }

    auto ids{profile_files::discover_profiles(files, saves_id)};
    if (!ids) {
        return std::unexpected{std::move(ids.error())};
    }

    std::string const default_id{"Default Profile"};
    if (ids->empty() && !*selection) {
        ProfileClass initial{.profile_id = NonEmptyString::make(default_id),
                             .display_name = NonEmptyString::make(default_id),
                             .created_at = current_timestamp()};
        ids->push_back(default_id);
        ProfileManager manager{
            std::move(files), saves_id, scripts_id, std::move(*ids), std::move(initial)};
        if (auto saved{manager.save_and_select(manager.active_)}; !saved) {
            return std::unexpected{std::move(saved.error())};
        }

        return manager;
    }

    std::string id;
    if (*selection) {
        id = (**selection).active_profile_id.get();
        if (!std::ranges::contains(*ids, id)) {
            return std::unexpected{std::format("Missing selected profile {} in {}", id, root)};
        }
    } else {
        id = std::ranges::contains(*ids, default_id) ? default_id : (*ids)[0];
    }

    auto active{profile_files::read_profile(files, saves_id, scripts_id, id)};
    if (!active) {
        return std::unexpected{std::move(active.error())};
    }

    return ProfileManager{
        std::move(files), saves_id, scripts_id, std::move(*ids), std::move(*active)};
}

auto ProfileManager::refresh() -> std::expected<void, std::string> {
    auto ids{profile_files::discover_profiles(files_, root_)};
    if (!ids) {
        return std::unexpected{std::move(ids.error())};
    }

    profile_ids_ = std::move(*ids);
    return {};
}

auto ProfileManager::load_profile(std::string const& id)
    -> std::expected<ProfileClass, std::string> {
    if (id == active_profile_id()) {
        ProfileClass snapshot{.version = active_.version,
                              .profile_id = active_.profile_id,
                              .display_name = active_.display_name,
                              .created_at = active_.created_at};
        snapshot.score_records.push_back(active_.score_records);
        return snapshot;
    }

    if (!valid_profile_file_id(id)) {
        return profile_files::failure(files_.path(root_), "Invalid profile ID");
    }
    return profile_files::read_profile(files_, root_, script_root_, id);
}

auto ProfileManager::save(ProfileClass const& profile) -> std::expected<void, std::string> {
    auto const& id{profile.profile_id.ref()};
    if (profile.version != ProfileClass::current_version) {
        return profile_files::failure(files_.path(root_), "Invalid profile version");
    }
    if (auto valid{profile_files::validate_score_enums(profile)}; !valid) {
        return profile_files::failure(files_.path(root_), valid.error());
    }
    auto const file{profile_files::profile_file(files_, root_, id)};
    return profile_files::save_data(files_, script_root_, root_, file, profile, id);
}

auto ProfileManager::select(std::string const& id) -> std::expected<void, std::string> {
    auto const file{profile_files::profile_file(files_, root_, "selection")};
    return profile_files::save_data(
        files_,
        script_root_,
        root_,
        file,
        ProfileSelection{.active_profile_id = NonEmptyString::make(id)});
}

auto ProfileManager::save_and_select(ProfileClass const& profile)
    -> std::expected<void, std::string> {
    if (auto saved{save(profile)}; !saved) {
        return saved;
    }
    auto const& id{profile.profile_id.ref()};
    auto selected{select(id)};
    if (!selected) {
        auto const file{profile_files::profile_file(files_, root_, id)};
        if (auto removed{files_.remove_file(file)}; !removed) {
            selected.error() += std::format("; {}: {} failed ({})",
                                            files_.path(file),
                                            removed.error().operation,
                                            removed.error().code);
        }
    }
    return selected;
}
}
