#include <ioj/profiles/profile_storage.h>

#include <ioj/ascii.h>
#include <ioj/constrained_strings.h>
#include <ioj/enum_traits.h>
#include <ioj/files.h>
#include <ioj/profiles/profile_id.h>
#include <ioj/profiles/profile_selection_reader.h>
#include <ioj/profiles/profile_selection_writer.h>
#include <ioj/profiles/profile_snapshot_reader.h>
#include <ioj/profiles/profile_snapshot_writer.h>
#include <ioj/profiles/save_version.h>
#include <ioj/s7/ast_limits.h>
#include <ioj/s7/interpreter.h>
#include <ioj/s7/interpreter_options.h>
#include <ioj/s7/read_mode.h>
#include <ioj/s7/reader.h>
#include <ioj/s7/record_constructors.h>
#include <ioj/s7/writer.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <cstdint>
#include <format>
#include <fstream>
#include <limits>
#include <map>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace ioj::profiles {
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
#ifdef _WIN32
    return MultiByteToWideChar(CP_UTF8,
                               MB_ERR_INVALID_CHARS,
                               value.data(),
                               static_cast<int>(value.size()),
                               nullptr,
                               0) > 0;
#else
    return true;
#endif
}
namespace profile_files {
inline constexpr std::uintmax_t maximum_file_size{64 * 1024 * 1024};

auto with_suffix(std::filesystem::path const& path, std::string_view suffix)
    -> std::filesystem::path {
    auto result{path};
    result += suffix;
    return result;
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
auto write_and_flush(std::filesystem::path const& path, std::string_view const bytes, bool& created)
    -> bool {
#ifdef _WIN32
    auto const file{CreateFileW(
        path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    created = true;
    DWORD written{};
    auto const succeeded{
        bytes.size() <= std::numeric_limits<DWORD>::max() &&
        WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
        written == bytes.size() && FlushFileBuffers(file)};
    CloseHandle(file);
    return succeeded;
#else
    auto const file{::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600)};
    if (file < 0) {
        return false;
    }
    created = true;
    std::size_t offset{};
    while (offset < bytes.size()) {
        auto const written{::write(file, bytes.data() + offset, bytes.size() - offset)};
        if (written <= 0) {
            ::close(file);
            return false;
        }
        offset += static_cast<std::size_t>(written);
    }
    auto const succeeded{::fsync(file) == 0};
    ::close(file);
    return succeeded;
#endif
}
auto replace_file(std::filesystem::path const& path, std::filesystem::path const& temporary)
    -> bool {
#ifdef _WIN32
    return MoveFileExW(temporary.c_str(),
                       path.c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        return false;
    }
    auto const directory{::open(path.parent_path().c_str(), O_RDONLY | O_DIRECTORY)};
    if (directory < 0) {
        return false;
    }
    auto const flushed{::fsync(directory) == 0};
    ::close(directory);
    return flushed;
#endif
}

auto failure(std::filesystem::path const& path, std::string_view operation)
    -> std::unexpected<std::string> {
    return std::unexpected{std::format("{}: {}", path_to_utf8(path), operation)};
}
auto data_error(s7::AstDiagnostics const& errors) -> std::string {
    auto const& first{errors.front()};
    return std::format("{}: {}", first.node_path, first.message);
}
auto profile_path(std::filesystem::path const& root, std::string const& id)
    -> std::filesystem::path {
    auto const filename{std::format("{}.bsave", id)};
    return root / std::filesystem::path{std::u8string{filename.begin(), filename.end()}};
}
auto validate_score_enums(ProfileSnapshot const& profile) -> std::expected<void, std::string> {
    auto const count{profile.score_records.size()};
    for (std::size_t index{}; index < count; ++index) {
        auto const& record{profile.score_records[index]};
        if (!ioj::is_valid(record.team) || !ioj::is_valid(record.outcome) ||
            !ioj::is_valid(record.end_reason)) {
            return std::unexpected{std::format("Score {} contains an invalid enum value", index)};
        }
    }
    return {};
}

auto read_bytes(std::filesystem::path const& path)
    -> std::expected<std::optional<std::string>, std::string> {
    std::error_code ec;
    auto size{std::filesystem::file_size(path, ec)};
    if (ec == std::errc::no_such_file_or_directory) {
        return std::nullopt;
    }
    if (ec) {
        return failure(path, ec.message());
    }
    if (size > maximum_file_size) {
        return failure(path, "Save exceeds file size limit");
    }
    std::ifstream in{path, std::ios::binary};
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!in.read(bytes.data(), static_cast<std::streamsize>(size)) ||
        in.peek() != std::char_traits<char>::eof()) {
        return failure(path, "Could not read complete save");
    }
    return bytes;
}

template <typename T>
auto read_generation(std::filesystem::path const& path,
                     std::string_view id,
                     std::string* original = nullptr)
    -> std::expected<std::optional<T>, std::string> {
    auto bytes{read_bytes(path)};
    if (!bytes) {
        return std::unexpected{std::move(bytes.error())};
    }
    if (!*bytes) {
        return std::nullopt;
    }
    std::string_view text{**bytes};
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
    s7::Interpreter interpreter{{.script_library_root_utf8 = path_to_utf8(path.parent_path()),
                                 .max_loaded_file_bytes = maximum_file_size,
                                 .max_total_loaded_bytes = maximum_file_size}};
    if (auto initialized{
            interpreter.evaluate(std::format("(begin\n{}\n)", s7::s7_record_constructors()))};
        !initialized) {
        return failure(path, initialized.error());
    }
    constexpr char const* export_name{std::same_as<T, ProfileSnapshot> ? "profile" : "selection"};
    auto ast{interpreter.import_source_ast(text,
                                           path_to_utf8(path),
                                           export_name,
                                           {.max_nodes = maximum_file_size,
                                            .max_child_indices = maximum_file_size,
                                            .max_text_bytes = maximum_file_size})};
    if (!ast) {
        return failure(path, data_error(ast.error()));
    }
    auto value{s7::read<T>(s7::Reader{*ast, s7::ReadMode::Snapshot}, ast->root, "$")};
    if (!value) {
        return failure(path, data_error(value.error()));
    }
    if (value->version != save_version) {
        return failure(path, std::format("Unsupported save version {}", value->version));
    }
    if constexpr (std::same_as<T, ProfileSnapshot>) {
        if (value->metadata.profile_id.ref() != id) {
            return failure(path, "Profile ID differs from filename");
        }
    } else if (!valid_profile_file_id(value->active_profile_id.ref())) {
        return failure(path, "Invalid selected profile ID");
    }
    if (original != nullptr) {
        *original = std::move(**bytes);
    }
    return std::move(*value);
}

template <typename T>
auto load_data(std::filesystem::path const& path, std::string_view id = {})
    -> std::expected<std::optional<T>, std::string> {
    auto primary{read_generation<T>(path, id)};
    if (primary && *primary) {
        return primary;
    }
    auto backup{read_generation<T>(with_suffix(path, ".bak"), id)};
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
auto publish_bytes(std::filesystem::path const& path, std::string_view bytes)
    -> std::expected<void, std::string> {
    auto temporary{with_suffix(path, ".tmp." + make_profile_id())};
    bool created{};
    if (write_and_flush(temporary, bytes, created) && replace_file(path, temporary)) {
        return {};
    }
    std::error_code ec;
    if (created) {
        std::filesystem::remove(temporary, ec);
    }
    return failure(path,
                   ec ? "Publish failed; temporary cleanup failed: " + ec.message()
                      : "Could not flush or replace file");
}

template <typename T>
auto save_data(std::filesystem::path const& path, T const& value, std::string_view id = {})
    -> std::expected<void, std::string> {
    constexpr char const* export_name{std::same_as<T, ProfileSnapshot> ? "profile" : "selection"};
    auto const data{std::format(
        "(export {})\n(define {} {})\n", export_name, export_name, s7::serialize(value))};
    auto const bytes{std::format("; crc32 {:08x}\n{}", checksum(data), data)};
    if (bytes.size() > maximum_file_size) {
        return failure(path, "Save exceeds file size limit");
    }
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        return failure(path, ec.message());
    }
    std::string original;
    auto current{read_generation<T>(path, id, &original)};
    if (current && *current) {
        auto backed_up{publish_bytes(with_suffix(path, ".bak"), original)};
        if (!backed_up) {
            return backed_up;
        }
    } else if (!current) {
        auto backup{read_generation<T>(with_suffix(path, ".bak"), id)};
        if (!backup || !*backup) {
            return std::unexpected{std::move(current.error())};
        }
    }
    return publish_bytes(path, bytes);
}
}

auto ProfileStorage::at(std::filesystem::path const& root)
    -> std::expected<ProfileStorage, std::string> {
    std::error_code ec;
    auto path{std::filesystem::absolute(root, ec)};
    if (ec) {
        return profile_files::failure(root, ec.message());
    }
    path = path.lexically_normal();
    if (path.filename().empty() && path.has_relative_path()) {
        path = path.parent_path();
    }
    return ProfileStorage{std::move(path)};
}
auto ProfileStorage::profile_ids() const -> std::expected<std::vector<std::string>, std::string> {
    std::vector<std::string> ids;
    std::error_code ec;
    std::filesystem::directory_iterator it{root_, ec};
    if (ec == std::errc::no_such_file_or_directory) {
        return std::vector<std::string>{};
    }
    for (; !ec && it != std::filesystem::directory_iterator{}; it.increment(ec)) {
        auto const name{path_to_utf8(it->path().filename())};
        std::string_view id{name};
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
        if (!it->is_regular_file(ec)) {
            if (ec) {
                return profile_files::failure(it->path(), ec.message());
            }
            continue;
        }
        ids.emplace_back(id);
    }
    if (ec) {
        return profile_files::failure(root_, ec.message());
    }
    std::ranges::sort(ids);
    ids.erase(std::ranges::unique(ids).begin(), ids.end());
    return ids;
}
auto ProfileStorage::load(std::string const& id) const
    -> std::expected<ProfileSnapshot, std::string> {
    if (!valid_profile_file_id(id)) {
        return profile_files::failure(root_, "Invalid profile ID");
    }
    auto path{profile_files::profile_path(root_, id)};
    auto data{profile_files::load_data<ProfileSnapshot>(path, id)};
    if (!data) {
        return std::unexpected{std::move(data.error())};
    }
    if (!*data) {
        return profile_files::failure(path, "Profile does not exist");
    }
    return std::move(**data);
}
auto ProfileStorage::save(ProfileSnapshot const& profile) const
    -> std::expected<void, std::string> {
    auto const& id{profile.metadata.profile_id.ref()};
    if (!valid_profile_file_id(id) || profile.version != save_version) {
        return profile_files::failure(root_, "Invalid profile ID or version");
    }
    if (auto valid{profile_files::validate_score_enums(profile)}; !valid) {
        return profile_files::failure(root_, valid.error());
    }
    return profile_files::save_data(profile_files::profile_path(root_, id), profile, id);
}
auto ProfileStorage::selection() const -> std::expected<std::optional<std::string>, std::string> {
    auto data{profile_files::load_data<ProfileSelection>(root_ / "selection.bsave")};
    if (!data) {
        return std::unexpected{std::move(data.error())};
    }
    if (!*data) {
        return std::nullopt;
    }
    return (**data).active_profile_id.get();
}
auto ProfileStorage::select(std::string const& id) const -> std::expected<void, std::string> {
    if (!valid_profile_file_id(id)) {
        return profile_files::failure(root_, "Invalid profile ID");
    }
    return profile_files::save_data(
        root_ / "selection.bsave", ProfileSelection{.active_profile_id = NonEmptyString::make(id)});
}
auto ProfileStorage::create_and_select(ProfileSnapshot const& profile) const
    -> std::expected<void, std::string> {
    if (auto saved{save(profile)}; !saved) {
        return saved;
    }
    auto const& id{profile.metadata.profile_id.ref()};
    auto selected{select(id)};
    if (!selected) {
        auto path{profile_files::profile_path(root_, id)};
        std::error_code ec;
        std::filesystem::remove(path, ec);
        if (ec) {
            selected.error() += std::format("; {}: {}", path_to_utf8(path), ec.message());
        }
    }
    return selected;
}
namespace profile_files {
auto latest_score_date(std::span<ScoreRecord const> records) -> std::optional<Timestamp> {
    auto const latest{std::ranges::max_element(records, {}, &ScoreRecord::date)};
    if (latest == records.end()) {
        return std::nullopt;
    }
    return latest->date;
}

// Remove only the staging directory successfully created by this publication.
struct StagingDirectory {
    ~StagingDirectory() {
        if (!path.empty()) {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
    }
    void discard(std::string& error) {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
        if (ec) {
            error +=
                std::format("; {}: Staging cleanup failed: {}", path_to_utf8(path), ec.message());
        }
        path.clear();
    }
    std::filesystem::path path;
};
auto publish_profiles(ProfileStorage const& destination,
                      std::span<ProfileSnapshot const> profiles,
                      std::string const& selected) -> std::expected<void, std::string> {
    auto const& root{destination.root()};
    auto staging{ProfileStorage::at(with_suffix(root, ".creating." + make_profile_id()))};
    if (!staging) {
        return std::unexpected{std::move(staging.error())};
    }
    std::error_code ec;
    std::filesystem::create_directories(root.parent_path(), ec);
    if (ec) {
        return failure(root.parent_path(), ec.message());
    }
    if (!std::filesystem::create_directory(staging->root(), ec)) {
        return failure(staging->root(), "Cannot create staging directory");
    }
    StagingDirectory cleanup{staging->root()};
    for (auto const& profile : profiles) {
        if (auto saved{staging->save(profile)}; !saved) {
            cleanup.discard(saved.error());
            return saved;
        }
    }
    if (auto saved{staging->select(selected)}; !saved) {
        cleanup.discard(saved.error());
        return saved;
    }
    std::filesystem::rename(staging->root(), root, ec);
    if (ec) {
        auto result{failure(root, ec.message())};
        cleanup.discard(result.error());
        return result;
    }
    cleanup.path.clear();
    return {};
}
auto clone(ProfileStorage const& source, ProfileStorage const& destination)
    -> std::expected<void, std::string> {
    if (source.root() == destination.root()) {
        return failure(source.root(), "Clone source and destination coincide");
    }
    auto existing{destination.profile_ids()};
    if (!existing) {
        return std::unexpected{std::move(existing.error())};
    }
    if (!existing->empty()) {
        return {};
    }
    auto ids{source.profile_ids()};
    if (!ids) {
        return std::unexpected{std::move(ids.error())};
    }
    if (ids->empty()) {
        return failure(source.root(), "No profiles to clone");
    }
    std::vector<ProfileSnapshot> snapshots;
    for (auto const& id : *ids) {
        auto value{source.load(id)};
        if (!value) {
            return std::unexpected{std::move(value.error())};
        }
        snapshots.push_back(std::move(*value));
    }
    auto selected{source.selection()};
    if (!selected) {
        return std::unexpected{std::move(selected.error())};
    }
    if (*selected && !std::ranges::contains(*ids, **selected)) {
        return failure(source.root(), "Selected profile is missing");
    }
    std::error_code ec;
    if (std::filesystem::exists(destination.root(), ec) &&
        !std::filesystem::is_empty(destination.root(), ec)) {
        return failure(destination.root(), "Clone destination must be empty");
    }
    if (ec) {
        return failure(destination.root(), ec.message());
    }
    if (std::filesystem::is_directory(destination.root(), ec)) {
        std::filesystem::remove(destination.root(), ec);
        if (ec) {
            return failure(destination.root(), ec.message());
        }
    }
    auto fallback{std::ranges::contains(*ids, "Default Profile") ? std::string{"Default Profile"}
                                                                 : ids->front()};
    return publish_profiles(destination, snapshots, selected->value_or(fallback));
}
}
auto clone_profile_files(std::filesystem::path const& source_root,
                         std::filesystem::path const& destination_root)
    -> std::expected<void, std::string> {
    auto source{ProfileStorage::at(source_root)};
    if (!source) {
        return std::unexpected{std::move(source.error())};
    }
    auto destination{ProfileStorage::at(destination_root)};
    if (!destination) {
        return std::unexpected{std::move(destination.error())};
    }
    return profile_files::clone(*source, *destination);
}
auto merge_profile_files(std::span<std::filesystem::path const> sources,
                         std::span<std::string const> excluded_profiles,
                         std::filesystem::path const& destination)
    -> std::expected<MergeSummary, std::string> {
    std::map<std::string, ProfileSnapshot> merged;
    MergeSummary summary;
    for (auto const& path : sources) {
        auto storage{ProfileStorage::at(path)};
        if (!storage) {
            return std::unexpected{std::move(storage.error())};
        }
        auto ids{storage->profile_ids()};
        if (!ids) {
            return std::unexpected{std::move(ids.error())};
        }
        if (ids->empty()) {
            return profile_files::failure(path, "No source profiles");
        }
        for (auto const& id : *ids) {
            if (std::ranges::contains(excluded_profiles, id)) {
                continue;
            }
            auto snapshot{storage->load(id)};
            if (!snapshot) {
                return std::unexpected{std::move(snapshot.error())};
            }
            ++summary.source_profile_count;
            summary.source_record_count += snapshot->score_records.size();
            auto [it, inserted]{
                merged.try_emplace(id, ProfileSnapshot{.metadata = snapshot->metadata})};
            auto& output{it->second};
            if (!inserted) {
                auto& metadata{output.metadata};
                auto const& incoming{snapshot->metadata};
                if (metadata.created_at == 0 ||
                    (incoming.created_at != 0 && incoming.created_at < metadata.created_at)) {
                    metadata.created_at = incoming.created_at;
                }
                if (profile_files::latest_score_date(snapshot->score_records) >
                    profile_files::latest_score_date(output.score_records)) {
                    metadata.display_name = incoming.display_name;
                }
            }
            for (auto& record : snapshot->score_records) {
                if (!std::ranges::contains(output.score_records, record)) {
                    output.score_records.push_back(std::move(record));
                }
            }
        }
    }
    if (merged.empty()) {
        return std::unexpected{"No profiles remained after exclusions"};
    }
    auto storage{ProfileStorage::at(destination)};
    if (!storage) {
        return std::unexpected{std::move(storage.error())};
    }
    std::error_code ec;
    if (std::filesystem::exists(storage->root(), ec) || ec) {
        return profile_files::failure(destination, "Destination already exists or is inaccessible");
    }
    auto selected{merged.contains("Default Profile") ? std::string{"Default Profile"}
                                                     : merged.begin()->first};
    std::vector<ProfileSnapshot> snapshots;
    for (auto& entry : merged) {
        auto& profile{entry.second};
        summary.unique_record_count += profile.score_records.size();
        snapshots.push_back(std::move(profile));
    }
    summary.profile_count = snapshots.size();
    auto published{profile_files::publish_profiles(*storage, snapshots, selected)};
    if (!published) {
        return std::unexpected{std::move(published.error())};
    }
    return summary;
}
}
