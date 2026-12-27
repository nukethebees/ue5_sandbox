#include "SpaceGame/simulation/SpaceGameLevelConfig.h"
#include <SpaceGame/defences/turrets/TestStaticTurretsProxy.h>

namespace ioj {
FScenarioClassConfig::FScenarioClassConfig()
    : static_turret_proxy_class{ATestStaticTurretsProxy::StaticClass()} {}
}
