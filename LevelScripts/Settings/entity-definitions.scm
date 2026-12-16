(import "Libraries/constructors.scm" entity-definitions capital-ship-definition turret-definition)
(export shared-entity-definitions)

(define shared-entity-definitions
  (entity-definitions
    :capital-ship (capital-ship-definition :launch-point-pattern "")
    :turret (turret-definition :fire-point #(0 0 1560))))
