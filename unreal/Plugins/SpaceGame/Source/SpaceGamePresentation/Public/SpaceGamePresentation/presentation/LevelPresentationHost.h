#pragma once

#include <ioj/presentation/level_init.h>
#include <SpaceGamePresentation/presentation/EntityOverlayPresentation.h>
#include <SpaceGamePresentation/presentation/LevelPresentation.h>

namespace ioj {
// The actor retains reflected component ownership. Initialise after the native level finishes
// initialisation, and reset before destroying that level or the components.
class SPACEGAMEPRESENTATION_API FLevelPresentationHost {
  public:
    FLevelPresentationHost() = default;
    FLevelPresentationHost(FLevelPresentationHost const&) = delete;
    FLevelPresentationHost(FLevelPresentationHost&&) = delete;
    auto operator=(FLevelPresentationHost const&) -> FLevelPresentationHost& = delete;
    auto operator=(FLevelPresentationHost&&) -> FLevelPresentationHost& = delete;

    void bind_components(FLevelPresentationComponents components);
    void initialise(FLevelVisualConfig config,
                    TOptional<FPlayerPresentationResources> player,
                    levels::ControlContext context,
                    sim::EntityTypeRadii const& radii,
                    presentation::LevelFrame const& frame);
    void reset();
    void tick(double dt, presentation::LevelFrame const& frame);

    void draw_overlay(FCanvas& canvas, TObjectPtr<UTextureRenderTarget2D>& output) const {
        overlay_.draw(canvas, output);
    }

  private:
    FLevelPresentationComponents components_;
    FEntityOverlayPresentation overlay_;
    TOptional<FLevelPresentation> presentation_;
};

} // namespace ioj
