(import "Libraries/formations.scm" entities-at positions-in-grid)
(import "Libraries/units.scm" q km m)
(import "Settings/level-defaults.scm" game-settings)
(export level-definition)

(define (wing team rotation x-km y-km)
  (let ((centre (vector (q x-km km) (q y-km km) 0)))
    (entities-at 'fighter team rotation
      (positions-in-grid centre #(25 10 20) (q 150 m)))))

(define (wing-row team rotation y-km)
  (apply append
    (map (lambda (x-km) (wing team rotation x-km y-km))
         '(-8 -4 0 4 8))))

(define level-definition
  (level :id 'fighter-swarm-benchmark :title "100,000 Fighter Swarm"
    :settings (copy-with game-settings
                (:collision-grid (:level-size (vector (q 20 km) (q 20 km) (q 4 km)))))
    :camera (camera :look-at '(blue-fighter-0)
                    :distance (q 6 km) :offset-direction #(-1 -1 0.7))
    :entities (append (wing-row 'blue #(0 90 0) -1)
                      (wing-row 'blue #(0 90 0) -3)
                      (wing-row 'red #(0 -90 0) 1)
                      (wing-row 'red #(0 -90 0) 3))))
