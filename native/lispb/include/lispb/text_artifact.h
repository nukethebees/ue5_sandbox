#pragma once

#include <filesystem>
#include <string>
namespace lispb {

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-bool-member"
#endif
struct TextArtifact {
    std::filesystem::path path;
    std::string content;
    bool format_generated{false};

    auto operator==(TextArtifact const&) const -> bool = default;
};
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

}
