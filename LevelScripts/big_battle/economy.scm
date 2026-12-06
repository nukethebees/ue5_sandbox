(export battle-economy)

(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))

(define deposit-metres '(-2400 0 1800))

(define (offset-metres origin offset)
  (map (lambda (a b) (q (+ a b) m)) origin offset))

(define (trade-site team site origin-metres west-resource east-resource)
  (define (position x y z)
    (offset-metres origin-metres (list x y z)))
  (define (id name role)
    (string->symbol (format #f "~A-~A-~A" team name role)))

  ;; The depots' docks face south. Run the supply cables from the north,
  ;; above the depot roofs, leaving a clear east-west flight path.
  (define (route resource x)
    (define contested (eq? resource 'royal-jelly))
    (define start
      (if contested
          (offset-metres deposit-metres
            (case team
              ((red) '(-240 -240 0))
              ((blue) '(240 240 0))
              ((green) '(-240 240 0))
              ((orange) '(240 -240 0))))
          (position (- x 115) -340 45)))
    (append
      (if contested '()
          (list (entity :id (id resource 'producer) :archetype 'resource-building :team team
                  :position (position (- x 150) 0 0)
                  :resource-building-mode 'producer :resource-type resource)))
      (list
        (entity :id (id resource 'consumer) :archetype 'resource-building :team team
          :position (position (+ x 150) 0 0)
          :resource-building-mode 'consumer :resource-type resource)
        (entity :id (id resource 'hauler) :archetype 'transport :team team :position start))))

  (append
    (list
      (entity :id (id site 'factory) :archetype 'points-factory :team team
        :position (position 0 800 0)))
    (route west-resource -400)
    (route east-resource 400)))

(define battle-economy
  (append
    (list (entity :id 'central-royal-jelly :archetype 'resource-deposit
            :position (map (lambda (distance) (q distance m)) deposit-metres)
            :resource-type 'royal-jelly))
    (trade-site 'red    'hub       '(1400 -4900 600)    'honey 'pollen)
    (trade-site 'red    'satellite '(-12800 -7200 700)  'wax 'royal-jelly)
    (trade-site 'blue   'hub       '(7300 8200 1600)    'honey 'pollen)
    (trade-site 'blue   'satellite '(7500 11900 2000)   'wax 'royal-jelly)
    (trade-site 'green  'hub       '(-2200 3900 600)    'honey 'pollen)
    (trade-site 'green  'satellite '(-12500 7400 700)   'wax 'royal-jelly)
    (trade-site 'orange 'hub       '(7900 -8700 1500)   'honey 'pollen)
    (trade-site 'orange 'satellite '(7800 -12500 2000)  'wax 'royal-jelly)))
