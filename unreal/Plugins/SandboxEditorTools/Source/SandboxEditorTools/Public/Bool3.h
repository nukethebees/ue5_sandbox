#pragma once

#include "CoreMinimal.h"

#include "Bool3.generated.h"

USTRUCT()
struct FRotationBool {
    GENERATED_BODY()

    bool pitch{true};
    bool yaw{true};
    bool roll{true};
};
