(import "Libraries/constructors.scm" entity camera level)
(import "Libraries/records.scm" copy-with)
(import "Libraries/formations.scm" entities-at positions-in-grid)
(import "Libraries/units.scm" q km m)
(import "Settings/level-defaults.scm" game-settings)
(export make-fighters grid-wing direct-wing make-swarm-level make-fighter-benchmark)

(define counts #(25 10 20))
(define spacing (q 150 m))

(define* (grid-wing team rotation centre (dimensions counts))
  (entities-at 'fighter team rotation (positions-in-grid centre dimensions spacing)))

(define (direct-wing team rotation centre)
  (define (first axis)
    (- (vector-ref centre axis) (/ (* (- (vector-ref counts axis) 1) spacing) 2)))
  (let ((nx (vector-ref counts 0)) (ny (vector-ref counts 1)) (nz (vector-ref counts 2))
        (x0 (first 0)) (y0 (first 1)) (z0 (first 2)))
    (let loop ((i (- (* nx ny nz) 1)) (fighters '()))
      (if (< i 0)
          fighters
          (let* ((row (quotient i nx))
                 (position (vector (+ x0 (* (modulo i nx) spacing))
                                   (+ y0 (* (modulo row ny) spacing))
                                   (+ z0 (* (quotient row ny) spacing)))))
            (loop (- i 1) (cons (entity :archetype 'fighter :team team
                                        :position position :rotation rotation)
                                fighters)))))))

(define (make-fighters wing)
  (define (wing-row team rotation y-km)
    (apply append
      (map (lambda (x-km) (wing team rotation (vector (q x-km km) (q y-km km) 0)))
           '(-8 -4 0 4 8))))
  (append (wing-row 'blue #(0 90 0) -1)
          (wing-row 'blue #(0 90 0) -3)
          (wing-row 'red #(0 -90 0) 1)
          (wing-row 'red #(0 -90 0) 3)))

(define swarm-settings
  (copy-with game-settings
    (:collision-grid (:level-size (vector (q 20 km) (q 20 km) (q 4 km))))))
(define swarm-camera
  (camera :target-entity-ids '(swarm-lead) :distance (q 6 km) :offset-direction #(-1 -1 0.7)))

(define (name-swarm-lead fighters)
  (cons (copy-with (car fighters) (:id 'swarm-lead)) (cdr fighters)))

(define (make-swarm-level fighters)
  (level :id 'fighter-swarm-benchmark
    :settings swarm-settings :camera swarm-camera :entities (name-swarm-lead fighters)))

(define (make-fighter-benchmark dimensions)
  (define fighters
    (append (grid-wing 'blue #(0 90 0) (vector 0 (q -825 m) 0) dimensions)
            (grid-wing 'red #(0 -90 0) (vector 0 (q 825 m) 0) dimensions)))
  (level :id 'fighter-scheduling-benchmark
    :settings (copy-with game-settings
                (:fighters (:max-live-auto-spawned-fighters (length fighters))
                           (:health 1073741823) (:laser (:damage 0))))
    :camera swarm-camera :entities (name-swarm-lead fighters)))
