#include <SpaceGame/ships/player/SpaceGamePlayerController.h>

#include <CQTest.h>
#include <Engine/Blueprint.h>
#include <Engine/BlueprintGeneratedClass.h>
#include <Engine/InputDelegateBinding.h>

TEST_CLASS(ControllerBlueprint, "SandboxEditor.Authoring")
{
    TEST_METHOD(ProductionControllerBlueprintHasNoInputGraph)
    {
        auto* const blueprint{LoadObject<UBlueprint>(
            nullptr,
            TEXT("/SpaceGame/Players/BP_SpaceGamePlayerController.BP_SpaceGamePlayerController"))};
        if (!TestRunner->TestNotNull(TEXT("Production controller Blueprint"), blueprint)) {
            return;
        }
        TestRunner->TestTrue(TEXT("Direct C++ controller parent"),
                             blueprint->ParentClass ==
                                 ioj::ASpaceGamePlayerController::StaticClass());
        auto const* const generated{Cast<UBlueprintGeneratedClass>(blueprint->GeneratedClass)};
        if (!TestRunner->TestNotNull(TEXT("Generated controller class"), generated)) {
            return;
        }

        for (auto const& binding_ptr : generated->DynamicBindingObjects) {
            auto const* const binding{binding_ptr.Get()};
            TestRunner->TestFalse(TEXT("No Blueprint input binding"),
                                  IsValid(binding) && binding->IsA<UInputDelegateBinding>());
        }
    }
};
