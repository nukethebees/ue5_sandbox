(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))

(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :relationships (team-relationships (enemies '(blue red)))
    :id 'fleet-overview
    :title "Fleet Overview"
    :description "A playerless battle viewed from an authored camera between two flagships."

    :camera (camera
      :look-at '(blue-capital red-capital)
      :distance (q 1800 m)
      :offset-direction '(-1 -1 0.6))

    :entities (with-turret-power (list
      (entity :id 'blue-capital :archetype 'capital-ship :team 'blue
        :position '(-70000 0 0))

      (entity :id 'blue-turret :archetype 'static-turret :team 'blue
        :position '(-55000 -25000 0))

      (entity :id 'red-capital :archetype 'capital-ship :team 'red
        :position '(70000 0 0)
        :rotation '(0 180 0))

      (entity :id 'red-turret :archetype 'static-turret :team 'red
        :position '(55000 25000 0)
        :rotation '(0 180 0))))))
