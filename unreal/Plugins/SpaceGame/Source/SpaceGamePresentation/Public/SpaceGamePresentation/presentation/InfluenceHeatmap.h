#pragma once

#include <ioj/min_max.h>

#include <CoreMinimal.h>

class SHeatmap2D;
class UGameViewportClient;

namespace ioj::presentation {
struct InfluenceGridView;
}

namespace ioj {
class FInfluenceHeatmap {
  public:
    void draw(UGameViewportClient* viewport, presentation::InfluenceGridView const& grid);

  private:
    void update_projection(presentation::InfluenceGridView const& grid);

    TSharedPtr<SHeatmap2D> chart_;
    TOptional<uint64> revision_;
    int32 team_index_{};
    int32 field_index_{};
    int32 projection_index_{};
    int32 slice_{};
    bool auto_range_{true};
    MinMax<float> projected_range_{0.f, 1.f};
    MinMax<float> colour_range_{0.f, 1.f};
};
}
