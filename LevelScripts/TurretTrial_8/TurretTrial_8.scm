(export level-definition)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define s (module-ref units 's))

(define turret-trial (module-ref (import-module "Libraries/turret-trials.scm") 'turret-trial))

(define level-definition
  (turret-trial 8
    "Clear two interlocking turret layers within 105 seconds."
    '(0 -75200 1000)
    '((-4000 7000 -2500)
      (4000 7000 -2500)
      (0 10000 -2500)
      (-4000 13000 -2500)
      (4000 13000 -2500)
      (0 7000 2500)
      (-4000 10000 2500)
      (4000 10000 2500)
      (0 13000 2500)
      (0 16000 2500))
    :time-limit (q 105 s)))
