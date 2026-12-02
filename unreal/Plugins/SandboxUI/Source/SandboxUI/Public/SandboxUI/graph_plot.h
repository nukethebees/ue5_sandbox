#pragma once

#include "Containers/Array.h"
#include "Containers/ArrayView.h"
#include "Internationalization/Text.h"
#include "Math/Color.h"
#include "Math/Vector2D.h"

enum class EGraphRangeMode : uint8 {
    Auto,
    AutoIncludeZero,
    Fixed,
};

enum class EGraphSeriesInterpolation : uint8 {
    Linear,
    StepAfter,
};

struct SANDBOXUI_API FGraphRange {
    double min{0.0};
    double max{1.0};

    bool operator==(FGraphRange const&) const = default;
};

struct SANDBOXUI_API FGraphAxisSettings {
    EGraphRangeMode range_mode{EGraphRangeMode::Auto};
    FGraphRange fixed_range{};

    bool operator==(FGraphAxisSettings const&) const = default;
};

struct SANDBOXUI_API FGraphSeriesStyle {
    FLinearColor color{FLinearColor::White};
    float thickness{1.0f};
    bool antialias{false};
    EGraphSeriesInterpolation interpolation{EGraphSeriesInterpolation::Linear};
};

/**
 * Non-owning views over one ordered graph series. The caller owns x and y and must keep their
 * storage valid until the series is replaced or the consuming graph is destroyed.
 */
struct SANDBOXUI_API FGraphSeriesView {
    FText name;

    // Empty x means implicit x = sample index.
    TConstArrayView<float> x;
    TConstArrayView<float> y;

    FGraphSeriesStyle style;
};

struct SANDBOXUI_API FGraphCachedSeries {
    FText name;
    FGraphSeriesStyle style;
    TArray<FVector2f> render_points;
};

class SANDBOXUI_API FGraphRenderCache {
  public:
    void set_series(TArray<FGraphSeriesView> series);
    [[nodiscard]] bool set_axis_settings(FGraphAxisSettings x_axis, FGraphAxisSettings y_axis);

    /** Rebuilds dirty cache data for the supplied plot-local size. */
    [[nodiscard]] bool update(FVector2f plot_size);

    auto get_series() const noexcept -> TConstArrayView<FGraphCachedSeries> {
        return cached_series_;
    }
    auto get_x_range() const noexcept -> FGraphRange { return x_range_; }
    auto get_y_range() const noexcept -> FGraphRange { return y_range_; }
  private:
    bool validate_series(FGraphSeriesView const& series, int32 series_index) const;
    void resolve_ranges(TConstArrayView<uint8> valid_series);
    void build_series(int32 series_index, FVector2f plot_size);

    TArray<FGraphSeriesView> series_;
    TArray<FGraphCachedSeries> cached_series_;
    TArray<uint8> valid_series_;
    FGraphAxisSettings x_axis_;
    FGraphAxisSettings y_axis_;
    FGraphRange x_range_;
    FGraphRange y_range_;
    FVector2f plot_size_{0.0f, 0.0f};
    bool dirty_{true};
};
