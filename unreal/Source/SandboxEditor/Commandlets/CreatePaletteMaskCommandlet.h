#pragma once

#include "Commandlets/Commandlet.h"

#include "CreatePaletteMaskCommandlet.generated.h"

UCLASS()
class UCreatePaletteMaskCommandlet final : public UCommandlet {
    GENERATED_BODY()
  public:
    UCreatePaletteMaskCommandlet();
    int32 Main(FString const& params) override;
};
