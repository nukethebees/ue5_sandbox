#pragma once

#include "SandboxEditor/levels/S7AuthoringResult.h"

#include <CoreMinimal.h>
#include <HAL/PlatformProcess.h>

class AS7LevelAuthoringDocument;
class FMonitoredProcess;
class ULevel;
class UWorld;

namespace ioj {
class USpaceGameLevelConfig;
class ATestSpaceShip;
}

namespace ioj::levels {
class LevelDefinition;
struct ObserverCameraPose;
}

namespace ioj::editor {
SANDBOXEDITOR_API auto prepare_staged_level(AS7LevelAuthoringDocument& document)
    -> S7AuthoringResult<FString>;
SANDBOXEDITOR_API auto launch_staged_level(FString const& level,
                                           bool exit_when_ready = false,
                                           levels::ObserverCameraPose const* view = nullptr,
                                           FString const& user_directory = {})
    -> S7AuthoringResult<FProcHandle>;
enum class CookAction { CookOnly, CookAndStage };
SANDBOXEDITOR_API auto start_development_cook(CookAction action) -> TUniquePtr<FMonitoredProcess>;
auto set_up_playable_s7_level(ULevel& level, AS7LevelAuthoringDocument& document)
    -> S7AuthoringResult<FString>;
SANDBOXEDITOR_API auto validate_playable_s7_definition(levels::LevelDefinition const& definition,
                                                       USpaceGameLevelConfig const& resources)
    -> S7AuthoringResult<void>;
}
