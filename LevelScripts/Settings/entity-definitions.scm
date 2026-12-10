(export shared-entity-definitions)

(define shared-entity-definitions
  (entity-definitions
    :capital-ship (capital-ship-definition)
    :turret (turret-definition :fire-point #(0 0 1560))))
