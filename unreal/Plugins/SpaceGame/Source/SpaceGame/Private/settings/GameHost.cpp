#if defined(UE_LIBRARY_ENABLED) && UE_LIBRARY_ENABLED
#include "SpaceGame/UnrealEndpoint.h"

#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericWindow.h"
#include "Slate/SceneViewport.h"
#include "UnrealEngine.h"
#include "Widgets/SWindow.h"

namespace ioj {
auto host::UnrealEndpoint::synchronize_viewport(ViewportUpdate const& update) -> bool {
    auto const [width, height]{update.size};
    auto& client{*GEngine->GameViewport};
    auto const window{client.GetWindow().ToSharedRef()};
    auto const native_window{window->GetNativeWindow().ToSharedRef()};
    auto* viewport{client.GetGameViewport()};
    auto& slate{FSlateApplication::Get()};

    GUELibraryOverrideSettings.WindowWidth = width;
    GUELibraryOverrideSettings.WindowHeight = height;
    GSystemResolution.ResX = width;
    GSystemResolution.ResY = height;

    native_window->ReshapeWindow(update.x, update.y, width, height);
    slate.OnMovedWindow(native_window, update.x, update.y);
    slate.OnSizeChanged(native_window, width, height);
    if (viewport && viewport->GetSizeXY() != FIntPoint{width, height}) {
        viewport->SetViewportSize(width, height);
        window->SetViewportSizeDrivenByWindow(true);
    }

    if (update.operation == ViewportOperation::Show) {
        slate.UsePlatformCursorForCursorUser(false);
        client.SetIgnoreInput(true);
        slate.ProcessApplicationActivationEvent(native_window->IsForegroundWindow());
    }

    auto const measured{window->GetSizeInScreen()};
    return measured.X == width && measured.Y == height && viewport &&
           viewport->GetSizeXY() == FIntPoint{width, height};
}

}
#endif
