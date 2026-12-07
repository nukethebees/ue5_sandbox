(export entities-at named-capitals positions-on-line positions-in-grid translate-positions)

;; Return entities in position order so generated IDs and spawn order remain stable.
(define (entities-at archetype team rotation positions)
  (map
    (lambda (position)
      (entity :archetype archetype :team team
        :position position :rotation rotation))
    positions))

;; Keep IDs beside their positions for units referenced by cameras or levels.
(define (named-capitals team rotation slots)
  (map
    (lambda (slot)
      (entity :id (car slot) :archetype 'capital-ship :team team
        :position (cadr slot) :rotation rotation))
    slots))

(define (positions-on-line count origin step)
  (unless (and (integer? count) (>= count 0))
    (error 'formation-error "Line position count must be a non-negative integer."))
  (let loop ((index 0) (positions '()))
    (if (= index count)
        (reverse positions)
        (loop (+ index 1)
          (cons (list
                  (+ (car origin) (* index (car step)))
                  (+ (cadr origin) (* index (cadr step)))
                  (+ (caddr origin) (* index (caddr step))))
                positions)))))

;; Centre the formation between its outermost positions, including on even-sized axes.
(define (positions-in-grid centre counts spacing)
  (define (valid-count? n) (and (integer? n) (>= n 0)))
  (unless (and (= (length counts) 3) (not (member #f (map valid-count? counts))))
    (error 'formation-error "Grid counts must be three non-negative integers."))
  (let* ((nx (car counts))
         (ny (cadr counts))
         (first (map (lambda (c n) (- c (/ (* (- n 1) spacing) 2))) centre counts)))
    (let loop ((i (- (apply * counts) 1)) (positions '()))
      (if (< i 0) positions
          (let ((row (quotient i nx)))
            (loop (- i 1)
              (cons (list (+ (car first) (* (modulo i nx) spacing))
                          (+ (cadr first) (* (modulo row ny) spacing))
                          (+ (caddr first) (* (quotient row ny) spacing)))
                    positions)))))))

(define (translate-positions origin positions)
  (map
    (lambda (position)
      (list (+ (car origin) (car position))
            (+ (cadr origin) (cadr position))
            (+ (caddr origin) (caddr position))))
    positions))
