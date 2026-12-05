(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))

(define entities-at (module-ref (import-module "Libraries/formations.scm") 'entities-at))

(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :relationships (team-relationships (enemies '(blue red)))
    :id 'spark-renderer-showcase
    :title "Spark Renderer Showcase"
    :description "An autonomous close-range crossfire staged to showcase analytic laser-impact sparks."

    :camera (camera
      :look-at '(blue-capital-left blue-capital-right
               red-capital-left red-capital-right)
      :distance (q 1500 m)
      :offset-direction '(-1 -1 0.7))

    :entities (with-turret-power (append
      (list
        (entity :id 'blue-capital-left :archetype 'capital-ship :team 'blue
          :position '(-35000 -65000 -6000)
          :rotation '(0 90 0)))

      (list
        (entity :id 'blue-capital-right :archetype 'capital-ship :team 'blue
          :position '(35000 -65000 6000)
          :rotation '(0 90 0)))

      (entities-at 'static-turret 'blue '(0 90 0)
        '((-45000 -25000 -3000)
          (-15000 -25000 3000)
          (15000 -25000 -3000)
          (45000 -25000 3000)))

      (entities-at 'static-turret 'red '(0 -90 0)
        '((-45000 25000 3000)
          (-15000 25000 -3000)
          (15000 25000 3000)
          (45000 25000 -3000)))

      (list
        (entity :id 'red-capital-left :archetype 'capital-ship :team 'red
          :position '(-35000 65000 6000)
          :rotation '(0 -90 0)))

      (list
        (entity :id 'red-capital-right :archetype 'capital-ship :team 'red
          :position '(35000 65000 -6000)
          :rotation '(0 -90 0)))))))
