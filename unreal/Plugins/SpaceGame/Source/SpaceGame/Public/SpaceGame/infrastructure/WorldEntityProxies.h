#pragma once

#include <SpaceGame/ships/fighter/TestFighterProxy.h>

#include "WorldEntityProxies.generated.h"

class UStaticMeshComponent;

namespace ioj {
UENUM()
enum class EPowerNodeMode : uint8 { Generator, Relay };
UENUM()
enum class EResourceBuildingMode : uint8 { Consumer, Producer };
UENUM()
enum class EResourceType : uint8 { Honey, Pollen, Wax, RoyalJelly };

UCLASS(meta = (DisplayName = "Mine Proxy"))
class SPACEGAME_API AMineProxy : public ATestFighterProxy {
    GENERATED_BODY()
  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
#if WITH_EDITOR
    bool CanEditChange(FProperty const* property) const override;
#endif
};

UCLASS(meta = (DisplayName = "Asteroid Proxy"))
class SPACEGAME_API AAsteroidProxy : public ATestFighterProxy {
    GENERATED_BODY()
  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
#if WITH_EDITOR
    bool CanEditChange(FProperty const* property) const override;
#endif
};

UCLASS(Abstract)
class SPACEGAME_API APowerProxyBase : public ATestFighterProxy {
    GENERATED_BODY()

  public:
    APowerProxyBase();

    virtual auto node_mode() const -> EPowerNodeMode { return EPowerNodeMode::Generator; }

  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
#if WITH_EDITOR
    void refresh_range_previews(settings::SettingsValues const& settings,
                                FLinearColor const& colour) override;
#endif

  public:
    UPROPERTY(EditInstanceOnly,
              Category = "Level Authoring",
              meta = (ClampMin = "0", DisplayName = "Connection Range (cm)"))
    TOptional<float> connection_range;

    UPROPERTY(EditInstanceOnly,
              Category = "Level Authoring",
              meta = (ClampMin = "0", DisplayName = "Supply Range (cm)"))
    TOptional<float> supply_range;

#if WITH_EDITORONLY_DATA
    UPROPERTY(EditInstanceOnly,
              Category = "Range Preview",
              meta = (DisplayName = "Show Supply Range"))
    bool show_supply_range{};

    UPROPERTY(EditInstanceOnly,
              Category = "Range Preview",
              meta = (DisplayName = "Show Connection Range"))
    bool show_connection_range{};

  private:
    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> supply_range_preview_;

    UPROPERTY()
    TObjectPtr<UStaticMeshComponent> connection_range_preview_;
#endif
};

UCLASS(NotPlaceable, meta = (DisplayName = "Power Node Proxy"))
class SPACEGAME_API APowerNodeProxy : public APowerProxyBase {
    GENERATED_BODY()

  public:
    auto node_mode() const -> EPowerNodeMode override { return power_node_mode; }

  private:
    UPROPERTY()
    EPowerNodeMode power_node_mode{EPowerNodeMode::Generator};
};

UCLASS(meta = (DisplayName = "Power Generator"))
class SPACEGAME_API APowerGeneratorProxy : public APowerProxyBase {
    GENERATED_BODY()

  public:
    auto node_mode() const -> EPowerNodeMode override { return EPowerNodeMode::Generator; }
};

UCLASS(meta = (DisplayName = "Power Relay"))
class SPACEGAME_API APowerRelayProxy : public APowerProxyBase {
    GENERATED_BODY()

  public:
    auto node_mode() const -> EPowerNodeMode override { return EPowerNodeMode::Relay; }
};

UCLASS(meta = (DisplayName = "Points Factory Proxy"))
class SPACEGAME_API APointsFactoryProxy : public ATestFighterProxy {
    GENERATED_BODY()
  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
};

UCLASS(meta = (DisplayName = "Resource Building Proxy"))
class SPACEGAME_API AResourceBuildingProxy : public ATestFighterProxy {
    GENERATED_BODY()
  public:
    UPROPERTY(EditInstanceOnly, Category = "Level Authoring")
    EResourceBuildingMode resource_building_mode{EResourceBuildingMode::Consumer};

    UPROPERTY(EditInstanceOnly, Category = "Level Authoring")
    EResourceType resource_type{EResourceType::Honey};

  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
};

UCLASS(meta = (DisplayName = "Transport Proxy"))
class SPACEGAME_API ATransportProxy : public ATestFighterProxy {
    GENERATED_BODY()
  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
};

UCLASS(meta = (DisplayName = "Missile Platform Proxy"))
class SPACEGAME_API AMissilePlatformProxy : public ATestFighterProxy {
    GENERATED_BODY()

  private:
    auto preview_mesh(USpaceGameLevelConfig const& config) const -> UStaticMesh* override;
};
}
