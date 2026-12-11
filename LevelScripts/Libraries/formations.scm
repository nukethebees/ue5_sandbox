(export entities-at positions-in-grid positions-on-line)

(define (entities-at archetype team rotation positions)
  (map (lambda (position)
         (entity :archetype archetype :team team
                 :position position :rotation rotation))
       positions))

;; Centre the grid between its outermost positions. X varies fastest.
(define (positions-in-grid centre counts spacing)
  (define (valid-count? n) (and (integer? n) (>= n 0)))
  (unless (and (= (length counts) 3) (not (member #f (map valid-count? counts))))
    (error 'formation-error "Grid counts must be three non-negative integers."))
  (let* ((nx (vector-ref counts 0))
         (ny (vector-ref counts 1))
         (nz (vector-ref counts 2))
         (first (lambda (axis count)
                  (- (vector-ref centre axis) (/ (* (- count 1) spacing) 2))))
         (x0 (first 0 nx))
         (y0 (first 1 ny))
         (z0 (first 2 nz)))
    (let loop ((i (- (* nx ny nz) 1)) (positions '()))
      (if (< i 0)
          positions
          (let ((row (quotient i nx)))
            (loop (- i 1)
                  (cons (vector (+ x0 (* (modulo i nx) spacing))
                                (+ y0 (* (modulo row ny) spacing))
                                (+ z0 (* (quotient row ny) spacing)))
                        positions)))))))


(define (positions-on-line count origin step)
  (unless (and (integer? count) (>= count 0))
    (error 'formation-error "Line position count must be a non-negative integer."))
  (let loop ((index (- count 1)) (positions '()))
    (if (< index 0)
        positions
        (loop (- index 1)
          (cons (vector (+ (vector-ref origin 0) (* index (vector-ref step 0)))
                        (+ (vector-ref origin 1) (* index (vector-ref step 1)))
                        (+ (vector-ref origin 2) (* index (vector-ref step 2))))
                positions)))))
