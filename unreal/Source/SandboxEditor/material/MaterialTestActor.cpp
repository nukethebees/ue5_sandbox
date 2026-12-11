#include "SandboxEditor/material/MaterialTestActor.h"

#include <Components/InstancedStaticMeshComponent.h>
#include <Engine/StaticMesh.h>
#include <Materials/MaterialInstanceDynamic.h>
#include <SceneDefinitions.h>
#include <SceneTypes.h>
#include <UObject/ConstructorHelpers.h>

namespace {
auto pack_material_test_channels(TArray<FMaterialTestChannel> const& entries, int32 limit)
    -> TArray<float> {
    TArray<float> data;
    for (auto const& entry : entries) {
        if (entry.start_index < 0 || entry.start_index >= limit) {
            continue;
        }

        float values[]{entry.colour.R, entry.colour.G, entry.colour.B, entry.colour.A};
        int32 count{4};
        switch (entry.value_type) {
            case EMaterialTestValueType::Scalar:
                values[0] = entry.scalar;
                count = 1;
                break;
            case EMaterialTestValueType::RGB:
                count = 3;
                break;
            case EMaterialTestValueType::RGBA:
                break;
        }

        count = FMath::Min(count, limit - entry.start_index);
        data.SetNumZeroed(FMath::Max(data.Num(), entry.start_index + count));
        for (int32 i{}; i < count; ++i) {
            data[entry.start_index + i] = values[i];
        }
    }
    return data;
}
}

AMaterialTestActor::AMaterialTestActor() {
    bIsEditorOnlyActor = true;
    preview_ = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PreviewMesh"));
    SetRootComponent(preview_);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> const cube{
        TEXT("/Engine/BasicShapes/Cube.Cube")};
    mesh = cube.Object;
}

void AMaterialTestActor::OnConstruction(FTransform const& transform) {
    Super::OnConstruction(transform);
    refresh_preview();
}

void AMaterialTestActor::PostRegisterAllComponents() {
    Super::PostRegisterAllComponents();
    if (HasAnyFlags(RF_WasLoaded)) {
        refresh_preview();
    }
}

void AMaterialTestActor::refresh_preview() {
    preview_->SetStaticMesh(mesh);
    if (preview_->GetInstanceCount() == 0) {
        preview_->AddInstance(FTransform::Identity);
    }

    constexpr int32 primitive_limit{FCustomPrimitiveData::NumCustomPrimitiveDataFloats};
    auto primitive_data{pack_material_test_channels(primitive_channels, primitive_limit)};
    primitive_data.SetNumZeroed(primitive_limit);
    preview_->SetDefaultCustomPrimitiveDataFloatArray(0, primitive_data);

    constexpr int32 instance_limit{(1 << INSTANCE_CUSTOM_DATA_COUNT_NUM_BITS) - 1};
    auto const instance_data{pack_material_test_channels(instance_channels, instance_limit)};
    preview_->SetNumCustomDataFloats(instance_data.Num());
    if (!instance_data.IsEmpty()) {
        preview_->SetCustomData(0, instance_data, true);
    }

    preview_->EmptyOverrideMaterials();
    if (!mesh || !mesh->GetStaticMaterials().IsValidIndex(material_slot)) {
        return;
    }

    auto* const parent{material_override ? material_override.Get()
                                         : mesh->GetMaterial(material_slot)};
    if (!parent || (named_scalars.IsEmpty() && named_colours.IsEmpty())) {
        preview_->SetMaterial(material_slot, material_override);
        return;
    }

    auto* const material{UMaterialInstanceDynamic::Create(parent, preview_)};
    material->SetFlags(RF_Transient);
    for (auto const& [name, value] : named_scalars) {
        material->SetScalarParameterValue(name, value);
    }
    for (auto const& [name, colour] : named_colours) {
        material->SetVectorParameterValue(name, colour);
    }
    preview_->SetMaterial(material_slot, material);
}
