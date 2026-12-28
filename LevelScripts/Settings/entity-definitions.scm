(import "Libraries/constructors.scm" entity-definitions turret-definition)
(export shared-entity-definitions)

(define shared-entity-definitions
  (entity-definitions
    :turret (turret-definition :fire-point #(0 0 1560))))
