(import "Libraries/records.scm" ioj-register-record ioj-logic-record)

(export logic
        all-of any-of not-of xor-of
        entity-destroyed entity-kills-reached entity-reached-position
        latch latched-true latched-false
        timer timer-elapsed spawn-group
        win change-points stop spawn start-timer
        on initially
        destroy-all destroy-any level-delay win-race)

(define *logic-context* #f)

(define (logic-context)
  (or *logic-context*
      (error 'logic-error "Constructor requires a logic block")))

(define (logic-add slot tag value)
  (let* ((context (logic-context))
         (items (vector-ref context slot))
         (index (length items)))
    (vector-set! context slot (cons value items))
    (vector tag context index)))

(define (logic-index value tag)
  (if (and (vector? value)
           (= (vector-length value) 3)
           (eq? (vector-ref value 0) tag)
           (eq? (vector-ref value 1) (logic-context)))
      (vector-ref value 2)
      (error 'logic-error "Expected a ~A handle from this logic block" tag)))

(define (call-with-logic body)
  (let ((previous *logic-context*)
        (context (vector '() '() 0 '() '() '())))
    (dynamic-wind
      (lambda () (set! *logic-context* context))
      (lambda ()
        (body)
        (ioj-logic-record
          (reverse (vector-ref context 0))
          (reverse (vector-ref context 1))
          (vector-ref context 2)
          (reverse (vector-ref context 3))
          (reverse (vector-ref context 4))
          (reverse (vector-ref context 5))))
      (lambda () (set! *logic-context* previous)))))

(define-macro (logic . body)
  `(,call-with-logic (lambda () #f ,@body)))

(define (logic-expression tag arguments)
  (logic-add 0 'expression (apply vector tag arguments)))

(for-each
  (lambda (tag) (ioj-register-record tag #(:children)))
  '(:all-of :any-of :not-of :xor-of))

(define (logic-composite tag children)
  (logic-expression tag
    (list (map (lambda (child) (logic-index child 'expression)) children))))

(define (all-of . children)
  (logic-composite :all-of children))

(define (any-of . children)
  (logic-composite :any-of children))

(define (not-of child)
  (logic-composite :not-of (list child)))

(define (xor-of . children)
  (logic-composite :xor-of children))

(define (entity-destroyed entity)
  (logic-expression :entity-destroyed (list entity)))

(define (entity-kills-reached entities kills)
  (logic-expression :entity-kills-reached (list entities kills)))

(define (entity-reached-position entity position radius)
  (logic-expression :entity-reached-position (list entity position radius)))

(define* (latch (when #f) (value #f))
  (logic-add 1 'latch
    (list (logic-index when 'expression)
          (logic-index value 'expression))))

(define (latched-true value)
  (logic-expression :latched-true (list (logic-index value 'latch))))

(define (latched-false value)
  (logic-expression :latched-false (list (logic-index value 'latch))))

(define (timer)
  (let* ((context (logic-context))
         (index (vector-ref context 2)))
    (vector-set! context 2 (+ index 1))
    (vector 'timer context index)))

(define (timer-elapsed value)
  (logic-expression :timer-elapsed (list (logic-index value 'timer))))

(define (spawn-group name entities)
  (logic-add 3 'spawn-group (list name entities)))

(define (logic-effect tag arguments)
  (vector 'effect (logic-context) (apply vector tag arguments)))

(define (win team)
  (logic-effect :win (list team)))

(define (change-points team delta)
  (logic-effect :change-points (list team delta)))

(define (stop)
  (logic-effect :stop '()))

(define (spawn group)
  (logic-effect :spawn (list (logic-index group 'spawn-group))))

(define (start-timer value seconds)
  (logic-effect :start-timer (list (logic-index value 'timer) seconds)))

(define (logic-effects effects)
  (map (lambda (effect) (logic-index effect 'effect))
       (if (vector? effects) (list effects) effects)))

(define* (on (when #f) (do #f))
  (logic-add 5 'rule
    (list (logic-index when 'expression)
          (logic-effects do))))

(define (initially . effects)
  (let ((context (logic-context)))
    (vector-set! context 4
      (append (reverse (logic-effects effects))
              (vector-ref context 4)))))

;; Require every listed entity to be destroyed.
(define (destroy-all ids)
  (apply all-of (map entity-destroyed ids)))

;; Require at least one listed entity to be destroyed.
(define (destroy-any ids)
  (apply any-of (map entity-destroyed ids)))

;; Test whether the specified simulation time has elapsed since level start.
(define (level-delay seconds)
  (let ((clock (timer)))
    (initially (start-timer clock seconds))
    (timer-elapsed clock)))

;; Award victory on the deciding tick, preferring success on ties.
(define (win-race team opponent success failure)
  (on :when success :do (win team))
  (on :when (all-of failure (not-of success)) :do (win opponent)))
