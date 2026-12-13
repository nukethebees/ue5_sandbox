#pragma once

namespace ioj::s7::detail {
inline constexpr char value_operations[] = R"SCM(
(define deep-copy
  (let ()
    ;; s7's tree-cyclic? checks pairs. Track enclosing vectors when crossing into their elements.
    (define (clone-tree value vectors)
      (when (and (pair? value) (tree-cyclic? value)) (error 'record-error "Cyclic configuration value"))
      (clone value vectors))
    (define (clone value vectors)
      (cond ((pair? value) (cons (clone (car value) vectors) (clone (cdr value) vectors)))
            ((string? value) (string-copy value))
            ((or (float-vector? value) (int-vector? value) (byte-vector? value)) (copy value))
            ((vector? value)
             (when (memq value vectors) (error 'record-error "Cyclic configuration value"))
             (let ((result (copy value)) (parents (cons value vectors)))
               (define (fill-dimension sizes indices)
                 (do ((i 0 (+ i 1))) ((= i (car sizes)))
                   (let ((path (cons i indices)))
                     (if (pair? (cdr sizes))
                         (fill-dimension (cdr sizes) path)
                         (let ((index (reverse path)))
                           (apply vector-set! result
                                  (append index (list (clone-tree (apply vector-ref value index) parents)))))))))
               (if (= (vector-rank value) 1)
                   (do ((i 0 (+ i 1)) (n (length value))) ((= i n))
                     (vector-set! result i (clone-tree (vector-ref value i) parents)))
                   (fill-dimension (vector-dimensions value) ()))
               result))
            ((or (null? value) (symbol? value) (keyword? value) (number? value)
                 (boolean? value) (char? value)) value)
            (else (error 'record-error "Unsupported configuration value: ~S" (type-of value)))))
    (lambda (value) (clone-tree value ()))))
)SCM";
}
