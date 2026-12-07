(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define km (module-ref units 'km))
(define m (module-ref units 'm))
(define formations (import-module "Libraries/formations.scm"))
(define entities-at (module-ref formations 'entities-at))
(define positions-in-grid (module-ref formations 'positions-in-grid))
(define defaults (module-ref (import-module "Settings/level-defaults.scm") 'game-settings))

(define (km-position x y z) (list (q x km) (q y km) (q z km)))
(define extent (km-position 100 100 10))

;; Each pair faces across Y. The front wings start within laser range,
;; with flanking and reserve wings spread across several kilometres.
(define (fleet team flagship front side)
  (define rotation (list 0 (* -90 side) 0))
  (define (position x depth z)
    (map + front (km-position x (* side depth) z)))
  (define (wing x depth z)
    (entities-at 'fighter team rotation
      (positions-in-grid (position x depth z) '(50 10 5) (q 150 m))))
  (append
    (list (entity :id flagship :team team :archetype 'capital-ship
            :position (position 0 5 0) :rotation rotation))
    (entities-at 'capital-ship team rotation
      (list (position -6 8 1) (position 6 8 -1) (position 0 13 0)
            (position 2 5 0) (position -8 8 1) (position 8 8 -1) (position 2 13 0)))
    (wing 0 1 0) (wing 0 1 1.5) (wing -6 4 1) (wing 6 4 -1) (wing 0 10 0)))

(define (battlefront centre team-a flagship-a team-b flagship-b)
  (append (fleet team-a flagship-a centre -1)
          (fleet team-b flagship-b centre 1)))

(define level-definition
  (level :id 'six-faction-stress :title "Six-Faction Stress"
    :description "75,000 fighters and 48 capitals fight on three fronts."
    :settings (merge-settings defaults
      (settings
        :fighters (fighters :max-live-auto-spawned-fighters 0
          :laser (laser :max-distance (q 2.5 km)))
        :collision-grid (collision-grid :level-size extent
          :cell-size (list (q 100 m) (q 100 m) (q 100 m)))
        :influence-grid (influence-grid :level-size extent :cell-size (km-position 1 1 1))))
    :relationships (team-relationships
      (enemies '(blue red) '(blue green) '(blue magenta) '(blue white) '(blue yellow)
               '(red green) '(red magenta) '(red white) '(red yellow)
               '(green magenta) '(green white) '(green yellow)
               '(magenta white) '(magenta yellow) '(white yellow)))
    :camera (camera :look-at '(red-flagship blue-flagship)
              :distance (q 10 km) :offset-direction '(-1 -1 0.7))
    :entities (append
      (battlefront (km-position 0 0 0) 'red 'red-flagship 'blue 'blue-flagship)
      (battlefront (km-position -32 23 -2) 'green 'green-flagship 'white 'white-flagship)
      (battlefront (km-position 32 -23 2) 'magenta 'magenta-flagship 'yellow 'yellow-flagship))))
