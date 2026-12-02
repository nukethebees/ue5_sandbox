#pragma once

#include "CoreMinimal.h"

#include "TestShipTriggerMode.generated.h"
namespace ioj {
UENUM()
enum class ETestShipTriggerMode : uint8 {
    Single = 0 UMETA(DisplayName = "Single"),
    Burst3 = 1 UMETA(DisplayName = "Burst 3"),
    FullAuto = 2 UMETA(DisplayName = "Full Auto"),
};

} // namespace ioj
