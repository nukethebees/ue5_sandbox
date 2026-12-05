(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define cm (module-ref units 'cm))
(define m (module-ref units 'm))

(define with-turret-power
  (module-ref (import-module "Libraries/turret-power.scm") 'with-turret-power))

(define (emitter id team x y radius reach)
  (entity :id id :archetype 'static-turret :team team
    :position (list x y 0) :rotation '(-90 0 0)
    :weapon 'beam :beam-radius radius :beam (beam-weapon-override :max-distance reach :damage-per-second 0)))

(define (target id x y)
  (entity :id id :archetype 'static-turret :team 'white
    :position (list x y 0) :rotation '(90 0 0)
    :weapon 'beam :beam (beam-weapon-override :max-distance 0 :damage-per-second 0)))

(define level-definition
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings)
    :relationships (team-relationships (enemies '(blue white) '(green white) '(red white)))
    :id 'beam-showcase
    :title "Beam Showcase"
    :description "Watch three turret beams fire continuously. From left to right, their radii are 25, 80 and 180 cm."

    ; Offset the focus toward the red lane to leave space for the right-side HUD.
    :camera (camera
      :look-at '(blue-target red-emitter red-target)
      :distance (q 150 m)
      :offset-direction '(-1 0 1.8))

    :entities (with-turret-power (list
      (emitter 'blue-emitter 'blue -2280 -8000 (q 25 cm) (q 35 m))
      (target 'blue-target 2280 -8000)
      (emitter 'green-emitter 'green -3280 0 (q 80 cm) (q 55 m))
      (target 'green-target 3280 0)
      (emitter 'red-emitter 'red -4280 8000 (q 180 cm) (q 75 m))
      (target 'red-target 4280 8000)))))
