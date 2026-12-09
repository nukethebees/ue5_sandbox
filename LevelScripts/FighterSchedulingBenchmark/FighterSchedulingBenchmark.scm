(export level-definition)

(import "Libraries/units.scm" q m)

(import "Libraries/benchmark-fleet.scm" benchmark-fleet-level)

(define level-definition
  (benchmark-fleet-level 'fighter-scheduling-benchmark
    "Fighter Scheduling Benchmark"
    "Two dense capital fleets for saturating the configured fighter population cap."
    256 16 :front-separation (q 800 m)))
