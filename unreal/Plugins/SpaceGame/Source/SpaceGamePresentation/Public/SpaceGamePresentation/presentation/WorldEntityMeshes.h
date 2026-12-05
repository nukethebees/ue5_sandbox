#pragma once

#include <CoreMinimal.h>

#include "WorldEntityMeshes.generated.h"

class UStaticMesh;

namespace ioj {
enum class EWorldMesh : uint8 {
    Mine,
    PlayerBomb,
    Asteroid,
    Generator,
    Relay,
    PointsFactory,
    Consumer,
    Producer,
    Transport,
    MissilePlatform,
    Missile,
    Count
};

USTRUCT(BlueprintType)
struct SPACEGAMEPRESENTATION_API FWorldEntityMeshes {
    GENERATED_BODY()

    UStaticMesh* mesh(EWorldMesh slot) const;

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> mine{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> player_bomb{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> asteroid{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> generator{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> relay{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> points_factory{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> consumer{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> producer{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> transport{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> missile_platform{};

    UPROPERTY(EditAnywhere, Category = "Meshes")
    TObjectPtr<UStaticMesh> missile{};
};
}
