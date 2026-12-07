(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define km (module-ref units 'km))
(define m (module-ref units 'm))
(define formations (import-module "Libraries/formations.scm"))
(define entities-at (module-ref formations 'entities-at))
(define positions-in-grid (module-ref formations 'positions-in-grid))
(define positions-on-line (module-ref formations 'positions-on-line))
(define defaults (module-ref (import-module "Settings/level-defaults.scm") 'game-settings))

(define (km-position x y z) (list (q x km) (q y km) (q z km)))
(define extent (km-position 120 120 80))

;; Map formation width, battle depth and height onto world XYZ for each front.
(define (central-crossing x depth height) (list x depth height))
(define (upper-ridge x depth height) (list depth height x))
(define (lower-rift x depth height) (list height x depth))

(define (trade-site team centre resource)
  (define (position x y z)
    (map + centre (list (q x m) (q y m) (q z m))))
  ;; The receiver and factory sit beyond generator range. Haulers approach the west dock.
  (append
    (list
      (entity :archetype 'power-node :team team :power-node-mode 'generator
        :position (position 400 -2200 0))
      (entity :archetype 'power-node :team team :power-node-mode 'relay
        :position (position 400 0 0))
      (entity :archetype 'points-factory :team team :position (position 400 650 0))
      (entity :archetype 'resource-building :team team :resource-building-mode 'consumer
        :resource-type resource :position (position 0 350 0))
      (entity :archetype 'resource-deposit :resource-type resource
        :position (position -670 350 140)))
    (entities-at 'transport team '(0 0 0)
      (positions-on-line 15 (position -475 350 140) (list 0 (q -120 m) 0)))))

;; Five 5,000-fighter wings per fleet. The opposing vanguards open in laser range.
(define (fleet team flagship centre axes side rotation)
  (define (position x depth height)
    (map + centre (apply km-position (axes x (* side depth) height))))
  (define (wing x depth height)
    (entities-at 'fighter team rotation
      (positions-in-grid (position x depth height) (axes 25 10 20) (q 150 m))))
  (append
    (list (entity :id flagship :team team :archetype 'capital-ship
            :position (position 0 5 0) :rotation rotation))
    ;; The named flagship flies ahead of its 499 escorts.
    (entities-at 'capital-ship team rotation
      (cdr (positions-in-grid (position 0 7 0) (axes 25 4 5) (q 600 m))))
    (wing 0 1 0) (wing 0 1 4) (wing -7 4 7) (wing 7 4 -7) (wing 0 11 -3)
    (trade-site team (position -6 14 0) 'honey)
    (trade-site team (position -2 14 0) 'pollen)
    (trade-site team (position 2 14 0) 'wax)
    (trade-site team (position 6 14 0) 'royal-jelly)))

(define (battlefront centre axes team-a flagship-a rotation-a team-b flagship-b rotation-b)
  (append (fleet team-a flagship-a centre axes -1 rotation-a)
          (fleet team-b flagship-b centre axes 1 rotation-b)))

(define level-definition
  (level :id 'six-faction-stress :title "Six-Faction Stress"
    :description "150,000 fighters and 3,000 capitals fight at Central Crossing, Upper Ridge and Lower Rift while 360 transports supply the six fleets."
    :initial-game-arena-mib 20480
    :settings (merge-settings defaults
      (settings
        :fighters (fighters :max-live-auto-spawned-fighters 0
          :laser (laser :max-distance (q 2.5 km)))
        :collision-grid (collision-grid :level-size extent
          :cell-size (list (q 100 m) (q 100 m) (q 100 m)))
        :influence-grid (influence-grid :level-size extent :cell-size (km-position 2 2 2))))
    :relationships (team-relationships
      (enemies '(blue red) '(blue green) '(blue magenta) '(blue white) '(blue yellow)
               '(red green) '(red magenta) '(red white) '(red yellow)
               '(green magenta) '(green white) '(green yellow)
               '(magenta white) '(magenta yellow) '(white yellow)))
    :camera (camera :look-at '(red-flagship blue-flagship)
              :distance (q 10 km) :offset-direction '(-1 -1 0.7))
    :entities (append
      (battlefront (km-position 0 0 0) central-crossing
        'red 'red-flagship '(0 90 0) 'blue 'blue-flagship '(0 -90 0))
      (battlefront (km-position -38 32 21) upper-ridge
        'green 'green-flagship '(0 0 0) 'white 'white-flagship '(0 180 0))
      (battlefront (km-position 36 -30 -18) lower-rift
        'magenta 'magenta-flagship '(90 0 0) 'yellow 'yellow-flagship '(-90 0 0)))))
