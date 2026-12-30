#include <ioj/file_manager.h>

#include <cassert>

namespace ioj {
auto FileManager::register_path(std::string_view const name) noexcept -> FileId {
    auto const count{size()};
    for (std::uint32_t i{}; i < count; ++i) {
        if (names_.view(paths_[i]) == name) {
            return FileId{i};
        }
    }

    paths_.push_back(names_.append_terminated(name));
    return FileId{count};
}

auto FileManager::path(FileId const id) const noexcept -> std::string_view {
    assert(id.value < size());
    return names_.view(paths_[id.value]);
}

auto FileManager::c_str(FileId const id) const noexcept -> char const* {
    assert(id.value < size());
    return names_.c_str(paths_[id.value]);
}

auto FileManager::size() const noexcept -> std::uint32_t {
    return paths_.size();
}
}
