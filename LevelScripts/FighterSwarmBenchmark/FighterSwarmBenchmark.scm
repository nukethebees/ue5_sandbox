(import "FighterSwarmBenchmark/swarm.scm" make-fighters grid-wing make-swarm-level)
(export level-definition)

(define level-definition (make-swarm-level (make-fighters grid-wing)))
