(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))

(define benchmark-fleet-level (module-ref (import-module "Libraries/benchmark-fleet.scm") 'benchmark-fleet-level))

(define level-definition
  (benchmark-fleet-level 'fighter-scheduling-benchmark
    "Fighter Scheduling Benchmark"
    "Two dense capital fleets for saturating the configured fighter population cap."
    256 16 :front-separation (q 800 m)))
