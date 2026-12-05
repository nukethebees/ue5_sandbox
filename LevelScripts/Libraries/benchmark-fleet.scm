(export benchmark-fleet-level)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))
(define km (module-ref units 'km))

(define (benchmark-fleet-entities
          capital-count-per-team formation-columns front-separation)
  (define column-spacing (q 240 m))
  (define row-spacing (q 240 m))

  (define (make-indices count)
    (define (loop index result)
      (if (= index count)
        (reverse result)
        (loop (+ index 1) (cons index result))))
    (loop 0 '()))

  (define (capital-id team index)
    (string->symbol (format #f "~A-capital-~A" team index)))

  (define (make-capital team index formation-y row-direction yaw)
    (let ((column (modulo index formation-columns))
          (row (quotient index formation-columns)))
      (entity :id (capital-id team index) :archetype 'capital-ship :team team
        :position (list
          (* (- column (/ (- formation-columns 1) 2.0)) column-spacing)
          (+ formation-y (* row-direction row row-spacing))
          (* (- (modulo index 3) 1) (q 50 m)))
        :rotation (list 0 yaw 0))))

  (define (make-fleet team formation-y row-direction yaw)
    (map
      (lambda (index)
        (make-capital team index formation-y row-direction yaw))
      (make-indices capital-count-per-team)))

  (append
    (make-fleet 'blue (- (/ front-separation 2)) -1 90)
    (make-fleet 'red (/ front-separation 2) 1 -90)))

(define* (benchmark-fleet-level id title description capital-count-per-team formation-columns
                               (front-separation (q 2.4 km)))
  (level :settings (module-ref (import-module "Settings/level-defaults.scm") 'game-settings) :id id :title title :description description
    :relationships (team-relationships (enemies '(blue red)))
    :camera (camera
      :look-at '(blue-capital-0 red-capital-0)
      :distance (q 5.2 km)
      :offset-direction '(-1 -1 0.7))
    :entities (benchmark-fleet-entities
                capital-count-per-team formation-columns front-separation)))
