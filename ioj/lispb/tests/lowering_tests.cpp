#include "test_context.h"
#include "test_utilities.h"
#include "text_expectations.h"

#include <lispb/generated_file.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lispb::cpp {
using lispb::test_support::expect_contains_all;
using lispb::test_support::expect_contains_none;
namespace {

TEST(Lowering, PackedEnumOffsetsUseTheSmallestStorageIncludingTheSentinel) {
    for (auto const length : {254, 255, 65534, 65535}) {
        SCOPED_TRACE(length);
        TestContext ctx;
        auto const source{
            std::format("(export-cpp (header \"Test.h\" State)) (enum State "
                        ":helpers (to-serialized-string) (value Only :serialized-name \"{}\") "
                        ")",
                        std::string(length, 'x'))};
        auto const files{render_ok(ctx, analyze_ok(ctx, source))};
        ASSERT_EQ(files.size(), 1);
        auto const bits{length < 255 ? 8 : length < 65535 ? 16 : 32};
        EXPECT_NE(files.front().content.find(std::format("std::array<std::uint{}_t, 2>", bits)),
                  std::string::npos);
        EXPECT_NE(files.front().content.find(std::format("{{0, {}}}", length + 1)),
                  std::string::npos);
    }
}

TEST(Lowering, IncludesCountWhenSelectingEnumStringStorage) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(enum State :helpers (to-string) :count Count
  (value First)
  (value Second)
  (value Count :value 17))
(export-cpp (header "State.h" (namespace ioj State)))
)")};
    auto const files{render_ok(ctx, analyzed)};
    expect_contains_all(files.front().content,
                        {"SparseEnumStrings", "State::First, State::Second, State::Count"});
}

TEST(Lowering, EmitsStandaloneNativeEnumApi) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx,
                                   R"(
(enum NativeState
          :helpers (to-string to-display-string to-serialized-string try-parse-serialized traits)
          (value Idle :value 0 :display-name "Idle" :serialized-name "idle")
          (value Active :value 1 :display-name "Active" :serialized-name "active"))

(export-cpp (header NativeEnum.h (namespace ioj::fixture NativeState)))
)")};
    auto const files{render_ok(ctx, analyzed)};

    ASSERT_EQ(files.size(), 1);
    auto const& header{files.front().content};
    expect_contains_all(header,
                        {"using NativeStateUnderlying = std::uint8_t;",
                         "enum class NativeState : NativeStateUnderlying",
                         "try_parse_serialized_native_state",
                         "EnumTraits<fixture::NativeState>",
                         "std::array values{fixture::NativeState::Idle"});
    auto const namespace_start{header.find("namespace ioj {")};
    ASSERT_NE(namespace_start, std::string::npos);
    EXPECT_EQ(namespace_start, header.rfind("namespace ioj {"));
    EXPECT_FALSE(header.contains("CoreMinimal.h"));

    struct HelperSelection {
        std::string_view helper;
        std::string_view spelling;
    };
    constexpr HelperSelection selections[]{
        {"to-string", "using ioj::to_string;"},
        {"to-display-string", "using ioj::to_display_string;"},
        {"to-serialized-string", "using ioj::to_serialized_string;"},
        {"try-parse-serialized", "auto try_parse_serialized_state("},
        {"traits", "struct EnumTraits<"},
        {"cycle-next", "auto cycle_next("},
        {"cycle-previous", "auto cycle_previous("},
    };
    for (auto const& [helper, spelling] : selections) {
        TestContext selected_ctx;
        auto const source{std::format(R"(
(enum State :enum-array true :helpers ({})
              (value Idle :value 0 :serialized-name "idle"))

(export-cpp (header Selected.h State))
)",
                                      helper)};
        auto const selected{
            render_ok(selected_ctx, analyze_ok(selected_ctx, source)).front().content};
        for (auto const& [candidate, candidate_spelling] : selections) {
            EXPECT_EQ(selected.contains(candidate_spelling), candidate == helper)
                << spelling << ": " << candidate_spelling;
        }
        EXPECT_TRUE(selected.contains("enum_count<"));
        EXPECT_FALSE(selected.contains("std::array names"));
        EXPECT_EQ(selected.contains("<string_view>"),
                  helper == "try-parse" || helper == "try-parse-serialized");
        EXPECT_FALSE(selected.contains("<unordered_map>"));
    }
}

TEST(Lowering, GeneratesEnumFormatterWhenEnabled) {
    for (auto const enabled : {false, true}) {
        SCOPED_TRACE(enabled);
        TestContext ctx;
        auto const analyzed{analyze_ok(ctx,
                                       std::format(R"(
(enum State :helpers (to-string {})
              (value Ready))

(export-cpp (header States.h (namespace example State)))
)",
                                                   enabled ? "formatter" : ""))};
        auto const output{render_ok(ctx, analyzed).front().content};
        EXPECT_EQ(output.contains("ioj/enum_formatter.h"), enabled);
        EXPECT_EQ(output.contains("ioj::EnumFormatter<"), enabled);
        EXPECT_EQ(output.contains("struct formatter<"), enabled);
    }
}

TEST(Lowering, EnumFormatterRequiresNameConversion) {
    TestContext ctx;
    auto const analyzed{analyze_source(ctx, R"(
(enum State :helpers (formatter)
          (value Ready))

(export-cpp (header States.h State))
)")};
    ASSERT_FALSE(analyzed);
    EXPECT_EQ(ctx.diagnostics.message(analyzed.error()),
              "Enum 'State' formatter requires the to-string helper");
}

TEST(Lowering, EmitsResolvedCodesRegardlessOfExplicitInitializers) {
    auto render = [](std::string_view values) {
        TestContext ctx;
        auto const source{
            std::format(R"((enum State {}) (export-cpp (header "State.h" State)))", values)};
        auto const files{render_ok(ctx, analyze_ok(ctx, source))};
        return files.at(0).content;
    };

    auto const implicit{render("(value Idle) (value Busy :value 4) (value Done)")};
    EXPECT_EQ(implicit,
              render("(value Idle :value 0) (value Busy :value 4) (value Done :value 5)"));
    expect_contains_all(implicit, {"Idle = 0,", "Busy = 4,", "Done = 5,"});
}

TEST(Lowering, DerivesNativeEnumBackingFromSemanticWidthAndSignedness) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(enum SignedState :bit-width 12
          (value Below :value -1)
          (value Above :value 1))

(export-cpp (header NativeEnum.h (namespace fixture SignedState)))
)"))};

    ASSERT_EQ(files.size(), 1);
    auto const& header{files.front().content};
    expect_contains_all(header,
                        {"using SignedStateUnderlying = std::int16_t;",
                         "enum class SignedState : SignedStateUnderlying"});
    expect_contains_none(
        header, {"to_string(", "try_parse_", "EnumTraits<", "<optional>", "<string_view>"});
    EXPECT_TRUE(header.contains("#include <cstdint>"));
}

TEST(Lowering, DerivesFixedWidthEnumBackingWithoutNativeHelpers) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(enum EState :bit-width 12
          (value Idle :value 0)
          (value Maximum :value 4095))

(export-cpp (header States.h :source States.cpp EState))
)"))};
    ASSERT_EQ(files.size(), 2);
    auto const& header{files.front().content};

    EXPECT_TRUE(header.contains("#include <cstdint>"));
    EXPECT_FALSE(header.contains("#include \"CoreMinimal.h\""));
    expect_contains_all(
        header,
        {"using EStateUnderlying = std::uint16_t;", "enum class EState : EStateUnderlying"});
}

TEST(Lowering, EmitsOwningIntegerScalarWithInferredStorage) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(integer-scalar Index :bit-width 24)
        (integer-scalar Logical :bit-width 8)

(export-cpp (header "Values.h" Index))
)"))};
    ASSERT_EQ(files.size(), 1U);
    auto const& output{files.front().content};
    EXPECT_TRUE(output.contains("PackedValueBase<Index, ioj::PackedStorage<std::uint32_t, 24>"));
    EXPECT_TRUE(output.contains("using value_type = std::uint32_t;"));
    EXPECT_TRUE(output.contains("set_value("));
    expect_contains_none(output,
                         {"struct Logical",
                          "using storage_type",
                          "raw_value() const",
                          "from_raw(storage_type",
                          "using Value ="});
}

TEST(Lowering, EmitsPlainEnumsInTheirNamespace) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(enum EState (value Ready))

(export-cpp (header States.h :source States.cpp (namespace project::states EState)))
)"))};
    ASSERT_EQ(files.size(), 2);
    auto const& header{files.front().content};

    expect_contains_all(header,
                        {"namespace project::states",
                         "enum class EState",
                         "using EStateUnderlying = std::uint8_t;"});
}

TEST(Lowering, EmitsCountsForEnumArrays) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(enum EMode :enum-array true (value First) (value Second))

(export-cpp (header Modes.h :source Modes.cpp EMode))
)"))};
    ASSERT_EQ(files.size(), 2);
    auto const& header{files.front().content};

    expect_contains_all(
        header,
        {"#include \"ioj/enum_traits.h\"",
         "constexpr auto enum_count<::EMode>() noexcept -> std::size_t {\n    return 2ULL;\n}"});
    EXPECT_FALSE(header.contains("COUNT"));
}

TEST(Lowering, EnumCountsUseIojNamespaceForQualifiedHeaderOnlyEnums) {
    TestContext ctx;
    auto const files{render_ok(ctx, analyze_ok(ctx, R"(
(enum EState :enum-array true (value Ready))

(export-cpp (header States.h (namespace project::states EState)))
)"))};

    ASSERT_EQ(files.size(), 1);
    expect_contains_all(
        files.front().content,
        {"namespace ioj {",
         "enum_count<project::states::EState>() noexcept -> std::size_t {\n    return 1ULL;\n}"});
}

TEST(Lowering, GeneratesTypedSettingsApiAndRuntimeDescriptors) {
    TestContext ctx;
    auto const analyzed{analyze_ok(ctx, R"(
(record VideoSettings (member vsync bool) (member frame_limit @Real))
  (record FSettingsState (member video @VideoSettings))

(export-cpp (header "Preferences.h" (namespace game VideoSettings FSettingsState)))
(settings-module settings :namespace game :header "Settings.h" :source "Settings.cpp"
  :storage @FSettingsState
  (category video "Video")
  (setting vsync "VSync" :category video (control toggle))
  (setting frame_limit "Frame Limit" :category video
    :device controller (control choice :options-provider "frame_limits")))
)")};
    auto const files{render_ok(ctx, analyzed)};
    auto output = [&](std::filesystem::path const& path) -> std::string_view {
        auto const file{std::ranges::find(files, path, &GeneratedFile::path)};
        if (file == files.end()) {
            ADD_FAILURE() << "Missing generated file " << path;
            return {};
        }
        return file->content;
    };

    expect_contains_all(output("game_setting.h"),
                        {"enum class GameSetting : std::uint8_t", "VSync", "FrameLimit"});
    EXPECT_TRUE(output("game_setting_device.h").contains("enum class GameSettingDevice"));
    expect_contains_all(output("Settings.h"),
                        {"game_setting_descriptor.h",
                         "Preferences.h",
                         "visit_game_setting",
                         "set_game_setting_value"});
    expect_contains_all(output("Settings.cpp"),
                        {"GameSettingDevice::Controller",
                         "GameSettingOptionProvider::FrameLimits",
                         "state.video.frame_limit = value"});
}

} // namespace
} // namespace lispb::cpp
