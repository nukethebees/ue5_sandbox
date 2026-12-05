(export game-settings)

(define game-settings
  (merge-settings
    (module-ref (import-module "Settings/simulation.scm") 'simulation-settings)
    (module-ref (import-module "Settings/economy.scm") 'economy-settings)
    (module-ref (import-module "Settings/ordnance.scm") 'ordnance-settings)
    (module-ref (import-module "Settings/influence.scm") 'influence-settings)
    (module-ref (import-module "Settings/debug-window.scm") 'debug-window-settings)
    (module-ref (import-module "Settings/presentation.scm") 'presentation-settings)
    (settings :entity-geometry
      (module-ref (import-module "Settings/entity-geometry.scm") 'entity-geometry))))
