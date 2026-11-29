#pragma once

#include <ioj/host/message_storage.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ioj::host {
// The sender builds descriptors after enqueueing finishes. Payloads stay in its outbox.
class MessageViews {
  public:
    void clear() { memory_.release(); }

    template <typename T>
    auto column(std::vector<T> const& values) {
        if constexpr (requires(T const& value) { element(value); }) {
            using View = decltype(element(values.front()));
            static_assert(std::is_trivially_destructible_v<View>);
            if (values.empty()) {
                return std::span<View const>{};
            }

            auto* const first{
                std::pmr::polymorphic_allocator<View>{&memory_}.allocate(values.size())};
            auto* next{first};
            for (auto const& value : values) {
                std::construct_at(next++, element(value));
            }
            return std::span<View const>{first, values.size()};
        } else {
            static_assert(std::is_trivially_copyable_v<T>, "Provide a read-only payload view");
            return std::span<T const>{values};
        }
    }

  private:
    static auto element(std::string const& text) -> std::string_view { return text; }
    static auto element(MenuText const& text) -> MenuTextView {
        return {text.text, text.modifiers};
    }
    static auto element(MenuTarget const& target) -> MenuTargetView { return view(target); }
    static auto element(MenuMessage const& message) -> MenuMessageView {
        return {view(message.state), message.update.transform([](MenuUpdate const& update) {
                    return MenuUpdateView{view(update.target), update.operation};
                })};
    }
    static auto element(SettingsPresentation const& settings) -> SettingsPresentationView {
        return {settings.values, settings.resolutions};
    }
    static auto element(MenuTextEdit const& edit) -> MenuTextEditView {
        return {edit.control, edit.value};
    }
    static auto element(SettingsApplied const& reply) -> SettingsAppliedView {
        return {reply.operation, reply.category, reply.error};
    }
    static auto element(KeyboardLayout const& layout) -> KeyboardLayoutView {
        KeyboardLayoutView result{};
        std::ranges::copy(layout.names, result.names.begin());
        return result;
    }
    static auto element(SystemCapabilities const& value) -> SystemCapabilitiesView {
        return {
            .platform_name = value.platform_name,
            .host_architecture = value.host_architecture,
            .operating_system_version = value.operating_system_version,
            .operating_system_subversion = value.operating_system_subversion,
            .cpu_vendor = value.cpu_vendor,
            .cpu_brand = value.cpu_brand,
            .primary_gpu_brand = value.primary_gpu_brand,
            .physical_core_count = value.physical_core_count,
            .logical_core_count = value.logical_core_count,
            .total_physical_memory_bytes = value.total_physical_memory_bytes,
            .cpu_simd = value.cpu_simd,
            .windows = value.windows,
        };
    }
    static auto element(LevelCompletion const& message) -> LevelCompletionView {
        auto const& level{message.level};
        auto status{ScoreStatus::Unscored};
        if (level.score_eligible()) {
            status = message.new_best ? ScoreStatus::NewBest : ScoreStatus::Scored;
        }

        return {{levels::view(level.metadata),
                 level.reason,
                 level.winner,
                 level.outcome,
                 level.elapsed_time,
                 level.player_team_kills},
                status,
                message.show_results};
    }

    static auto element(levels::LevelId const& id) -> std::string_view { return id.value; }
    static auto element(profiles::UnlockCriterionStatus const& criterion)
        -> presentation::UnlockCriterionView {
        return {criterion.level_id.value, criterion.satisfied};
    }
    auto element(presentation::LevelListing const& row) -> presentation::LevelListingView {
        return {
            row.path,
            row.script,
            row.error,
            row.metadata.transform(levels::view),
            row.category,
            row.team_count,
            row.entity_count,
            row.progress,
            row.indicator,
            column(row.prerequisites.criteria),
            row.unlocked,
        };
    }
    auto element(levels::CampaignDefinition const& campaign) -> presentation::CampaignView {
        return {campaign.id.value, campaign.title, column(campaign.level_ids)};
    }
    auto element(presentation::LevelCatalog const& catalog) -> presentation::LevelCatalogView {
        return {
            catalog.directory, catalog.error, column(catalog.levels), column(catalog.campaigns)};
    }

    static auto element(profiles::LevelOutcomeStatistic const& statistic)
        -> presentation::OutcomeStatisticView {
        return {statistic.label, statistic.value};
    }
    auto element(profiles::LevelOutcomeSummary const& outcome) -> presentation::LevelOutcomeView {
        return {
            outcome.outcome_id,
            outcome.display_name,
            outcome.completed_at,
            outcome.simulation_duration_seconds,
            outcome.kills,
            outcome.result,
            column(outcome.statistics),
        };
    }
    auto element(presentation::ProfilePresentation const& browser) -> presentation::ProfileView {
        auto report{browser.report.transform([&](profiles::ProfileReport const& record) {
            auto const& metadata{record.metadata};
            return presentation::ProfileReportView{
                metadata.profile_id.ref(),
                metadata.display_name.ref(),
                metadata.created_at,
                record.last_played_at,
                record.total_simulation_duration_seconds,
                record.total_kills,
                column(record.outcomes),
            };
        })};
        return {browser.active_profile_id, column(browser.profile_ids), report, browser.error};
    }

    alignas(std::max_align_t) std::array<std::byte, 1024> local_;
    std::pmr::monotonic_buffer_resource memory_{local_.data(), local_.size()};
};
}
