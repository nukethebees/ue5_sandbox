(export app-settings)

(define app-settings
  (application
    :unlock-all-levels #f
    :start-levels-paused #f
    :print-save-data #f
    :frame-log-footer #f
    :observer (observer :max-speed 500000 :speed-step 5000)))
