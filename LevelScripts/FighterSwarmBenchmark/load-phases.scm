(import "FighterSwarmBenchmark/swarm.scm" make-fighters grid-wing direct-wing make-swarm-level)
(export ready build-grid! build-direct! construct! finished-level)

;; The native timer reads a scalar between phases. Keep the large value in
;; this module until the final read so timing a phase never copies its result.
(define ready #t)
(define current #f)
(define (build-grid!) (set! current (make-fighters grid-wing)) #t)
(define (build-direct!) (set! current (make-fighters direct-wing)) #t)
(define (construct!) (set! current (make-swarm-level current)) #t)
(define (finished-level) current)
