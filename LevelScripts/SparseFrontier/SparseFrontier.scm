(export level-definition)

(define defaults (module-ref (import-module "Settings/level-defaults.scm") 'game-settings))
(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))
(define hour (module-ref units 'hour))
(define world-size (map (lambda (extent) (q extent m)) '(40960 40960 20480)))
(define level-definition
  (level :id 'sparse-frontier :title "Sparse Frontier"
    :description "A fleet outpost in a 4.29-billion-cell collision grid, with isolated asteroids and static geometry at the far corners."
    :camera (camera :look-at '(outpost escort) :distance (q 650 m) :offset-direction '(-1 -1 0.6))
    :settings (merge-settings defaults
      (settings
        :collision-grid (collision-grid :level-size world-size
          :cell-size (make-list 3 (q 20 m)) :chunk-side 16)
        :influence-grid (influence-grid :level-size world-size
          :cell-size (make-list 3 (q 1280 m)))))
    :static-collision (list
      (world-aabb :min '(-1900000 -1900000 -900000) :max '(-1898000 -1898000 -898000))
      (world-aabb :min '(1900000 1900000 900000) :max '(1902000 1902000 902000)))
    :entities (list
      (entity :id 'outpost :archetype 'capital-ship :team 'blue
        :position '(0 0 0) :initial-spawn-delay (q 1 hour))
      (entity :id 'escort :archetype 'fighter :team 'blue :position '(0 20000 5000))
      (entity :id 'rock-west :archetype 'asteroid :position '(-1850000 1800000 -850000))
      (entity :id 'rock-east :archetype 'asteroid :position '(1850000 -1800000 850000)))))
