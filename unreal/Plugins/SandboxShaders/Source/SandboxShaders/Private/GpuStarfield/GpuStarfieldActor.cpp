#include "SandboxShaders/GpuStarfield/GpuStarfieldActor.h"

namespace ioj {
AGpuStarfieldActor::AGpuStarfieldActor() {
    PrimaryActorTick.bCanEverTick = false;

    starfield_component_ = CreateDefaultSubobject<UGpuStarfieldComponent>(TEXT("GpuStarfield"));
    SetRootComponent(starfield_component_);
}

void AGpuStarfieldActor::set_starfield_settings(starfield::StarfieldSettings const& settings) {
    starfield_component_->apply_settings(settings, colours);
}

} // namespace ioj
