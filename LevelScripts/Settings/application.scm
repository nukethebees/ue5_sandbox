(import "Libraries/constructors.scm" application observer)
(export app-settings)

(import "Libraries/units.scm" q m/s)

(define app-settings
  (application
    :unlock-all-levels #f
    :start-levels-paused #f
    :print-save-data #f
    :frame-log-footer #f
    :observer (observer :max-speed (q 5000 m/s) :speed-step (q 50 m/s))))
