(export q
  milli centi c deci d deca da hecto h kilo k mega M
  mm cm m km ms s minute hour Hz rpm deg deg/s
  cm/s m/s km/s km/h cm/s^2 m/s^2 km/s^2 dps)

(define (q value . factors)
  (apply * value factors))

;; The metre uses the symbol m, so the milli prefix is spelled out.
(define milli 1/1000)
(define centi 1/100)
(define deci 1/10)
(define deca 10)
(define hecto 100)
(define kilo 1000)
(define mega 1000000)
(define c centi)
(define d deci)
(define da deca)
(define h hecto)
(define k kilo)
(define M mega)

(define cm 1)
(define m 100)
(define mm (* milli m))
(define km (* kilo m))
(define s 1)
(define ms (* milli s))
(define minute (* 60 s))
(define hour (* 60 minute))

(define Hz (/ 1 s))
(define rpm (/ 1 minute))
(define deg 1)
(define deg/s (/ deg s))
(define cm/s (/ cm s))
(define m/s (/ m s))
(define km/s (/ km s))
(define km/h (/ km hour))
(define cm/s^2 (/ cm s s))
(define m/s^2 (/ m s s))
(define km/s^2 (/ km s s))
(define dps (/ 1 s))
