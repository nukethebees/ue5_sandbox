(export level-definition)

(define defaults (module-ref (import-module "Settings/level-defaults.scm") 'game-settings))
(define level-definition
  (level :id 'sparse-frontier :title "Sparse Frontier"
    :description "A fleet outpost in a 4.29-billion-cell collision grid, with isolated asteroids and static geometry at the far corners."
    :camera (camera :look-at '(outpost escort) :distance 65000 :offset-direction '(-1 -1 0.6))
    :settings (merge-settings defaults
      (settings
        :collision-grid (collision-grid :level-size '(4096000 4096000 2048000)
          :cell-size '(2000 2000 2000) :chunk-side 16)
        :influence-grid (influence-grid :level-size '(4096000 4096000 2048000)
          :cell-size '(128000 128000 128000))))
    :static-collision (list
      (world-aabb :min '(-1900000 -1900000 -900000) :max '(-1898000 -1898000 -898000))
      (world-aabb :min '(1900000 1900000 900000) :max '(1902000 1902000 902000)))
    :entities (list
      (entity :id 'outpost :archetype 'capital-ship :team 'blue
        :position '(0 0 0) :initial-spawn-delay 3600)
      (entity :id 'escort :archetype 'fighter :team 'blue :position '(0 20000 5000))
      (entity :id 'rock-west :archetype 'asteroid :position '(-1850000 1800000 -850000))
      (entity :id 'rock-east :archetype 'asteroid :position '(1850000 -1800000 850000)))))
