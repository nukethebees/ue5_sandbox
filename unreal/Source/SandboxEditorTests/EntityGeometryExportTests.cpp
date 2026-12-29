#include <SandboxEditor/EntityGeometryExport.h>

#include <CQTest.h>
#include <Engine/StaticMesh.h>
#include <Engine/StaticMeshSocket.h>
#include <HAL/FileManager.h>
#include <Misc/FileHelper.h>
#include <Misc/Guid.h>
#include <Misc/Paths.h>
#include <UObject/UObjectGlobals.h>

TEST_CLASS(EntityGeometryExport, "Sandbox.UnitTests")
{
    AFTER_EACH()
    {
        if (!source_directory_.IsEmpty()) {
            IFileManager::Get().DeleteDirectory(*source_directory_, false, true);
        }
    }

    TEST_METHOD(CarrierSocketsExportInNumericOrder)
    {
        auto* const mesh{NewObject<UStaticMesh>()};
        auto add_socket = [&](TCHAR const* name, FVector location, float yaw) {
            auto* const socket{NewObject<UStaticMeshSocket>(mesh)};
            socket->SocketName = name;
            socket->RelativeLocation = location;
            socket->RelativeRotation.Yaw = yaw;
            mesh->Sockets.Add(socket);
        };
        add_socket(TEXT("launch_point_10"), {100., 0., 0.}, 90.f);
        add_socket(TEXT("launch_point_02"), {}, 0.f);
        add_socket(TEXT("Gun"), {}, 0.f);
        add_socket(TEXT("launch_point_2"), {20., 0., 0.}, 0.f);

        auto points{ioj::editor::extract_launch_points(*mesh, TEXT("launch_point_%d"))};
        if (!TestRunner->TestTrue(TEXT("Two sockets match"), points && points->size() == 2)) {
            return;
        }
        TestRunner->TestEqual(TEXT("Socket 2 launches first"), (*points)[0].position.x(), 20.f);
        TestRunner->TestEqual(TEXT("Socket 10 launches second"), (*points)[1].position.x(), 100.f);
        TestRunner->TestTrue(TEXT("Socket axis supplies the launch direction"),
                             FMath::IsNearlyEqual((*points)[1].direction.y(), 1.f));
        auto missing{ioj::editor::extract_launch_points(*mesh, TEXT("hangar_%d"))};
        TestRunner->TestTrue(TEXT("No matches identify mesh and pattern"),
                             !missing && missing.error().Contains(mesh->GetPathName()) &&
                                 missing.error().Contains(TEXT("hangar_%d")));
    }

    TEST_METHOD(RepeatedGeometryExportsMatch)
    {
        source_directory_ = FPaths::Combine(
            FPaths::ProjectSavedDir(), TEXT("Automation"), FGuid::NewGuid().ToString());
        IFileManager::Get().MakeDirectory(*source_directory_, true);
        FString previous;
        for (auto const filename : {TEXT("first.scm"), TEXT("second.scm")}) {
            auto const path{FPaths::Combine(source_directory_, filename)};
            if (auto result{ioj::editor::export_entity_geometry(path)}; !result) {
                TestRunner->AddError(result.error());
                return;
            }

            FString source;
            if (!TestRunner->TestTrue(TEXT("Read exported module"),
                                      FFileHelper::LoadFileToString(source, *path))) {
                return;
            }

            if (!TestRunner->TestFalse(TEXT("Exported module has content"), source.IsEmpty())) {
                return;
            }

            if (!previous.IsEmpty()) {
                TestRunner->TestEqual(
                    TEXT("Identical assets give identical output"), source, previous);
            }
            previous = MoveTemp(source);
        }
    }

    FString source_directory_;
};
