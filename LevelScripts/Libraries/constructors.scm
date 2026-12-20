(import "Libraries/ioj-simulation-model.scm"
        attack-distance-band-value laser-sim-config overlap-response-config)
(import "Libraries/level-inputs.scm" mine-placement (minefield strict-minefield))
(import "Libraries/player-input.scm" flight-bindings)
(import "Libraries/s7-presentation-settings.scm"
        spark-range-endpoints space-dust-tuning team-colours aiming-cursor collision-visualization
        explosion-effect fighter-presentation capital-presentation player-presentation turret-presentation)
(import "Libraries/s7-starfield-settings.scm"
        generation-settings star-settings galactic-band-settings stellar-cluster-settings
        dust-lane-settings bright-star-settings twinkle-settings galactic-haze-settings
        galactic-core-settings nebular-knot-settings starfield-settings)
(import "Libraries/simulation-settings.scm"
        entity-limits capital-ship-sim-config mesh-bounds fighter-launch-point attachment-transform)
(import "Libraries/settings.scm"
        screen-resolution (video-settings strict-video-settings) audio-settings controls-settings
        game-settings-state)
(import "Libraries/records.scm" ioj-constructor ioj-logic-record ioj-register-record)

(export aiming-cursor application attachment-transform attack-distance-band-value audio-settings bright-star-settings
        camera campaign capital-ship-definition capital-ship-sim-config capital-presentation catalog
        overlap-response-config collision-visualization controls-settings dust-lane-settings entity
        entity-definitions entity-geometry entity-limits entity-overlay explosion
        explosion-effect fighters fighter-presentation flight-bindings galactic-band-settings
        galactic-core-settings galactic-haze-settings generation-settings gpu-sparks hud impact-sparks laser
        laser-sim-config laser-projectiles-presentation fighter-launch-point level level-completed
        mesh-bounds mine-placement minefield mines missiles nebular-knot-settings observer player-ship
        player-presentation presentation profile profile-metadata screen-resolution score
        selection settings soft-target space-dust-tuning spark-range-endpoints star-settings starfield-settings stellar-cluster-settings
        team-colours tick turret-definition turrets turret-presentation twinkle-settings game-settings-state
        video-settings)

(ioj-register-record :entity-destroyed #(:entity))
(ioj-register-record :entity-reached-position #(:entity :position :radius))
(ioj-register-record :entity-kills-reached #(:entities :kills))
(ioj-register-record :timer-elapsed #(:timer))
(ioj-register-record :latched-true #(:latch))
(ioj-register-record :latched-false #(:latch))
(ioj-register-record :change-points #(:team :delta))
(ioj-register-record :win #(:team))
(ioj-register-record :stop #())
(ioj-register-record :spawn #(:group))
(ioj-register-record :start-timer #(:timer :seconds))

(define camera (ioj-constructor :camera #(:target-entity-ids :offset-direction :distance) #f))
(define campaign (ioj-constructor :campaign #(:id :title :level-ids) #f))
(define level-completed (ioj-constructor :level-completed #(:level-id) #t))
(define strict-entity
  (ioj-constructor :entity
    #(:id :archetype :team :position :rotation :spawn-time-seconds :health :laser-damage
      :initial-spawn-delay :spawn-cooldown) #f))
(define strict-level
  (ioj-constructor :level
    #(:id :title :description :par-time :unlock :player :camera :settings :logic
      :mines :minefields :entities) #f))
(define strict-catalog (ioj-constructor :catalog #(:levels :campaigns) #f))

(define score
  (ioj-constructor :score
    #(:date :level-name :team :outcome :end-reason :kills :time-seconds) #f))
(define profile-metadata
  (ioj-constructor :profile-metadata
    #(:profile-id :display-name :created-at) #f))
(define profile (ioj-constructor :profile #(:version :metadata :score-records) #f))
(define selection (ioj-constructor :selection #(:version :active-profile-id) #f))

(define laser
  (ioj-constructor :laser
    #(:damage :projectile-speed :max-distance :fire-cooldown) #f))
(define fighters
  (ioj-constructor :fighters
    #(:max-live-auto-spawned-fighters :fire-dot-product-threshold :attack-distance-band :speed
      :turn-speed-unitless :avoidance-clear-update-frequency :avoidance-update-frequency
      :avoidance-active-update-frequency :avoidance-immediate-update-frequency
      :avoidance-lookahead-time :avoidance-clearance-buffer :separation-radius
      :separation-strength :steering-memory-duration :dense-traffic-neighbour-threshold :laser
      :health :attack-retry-cooldown :los-check-buffer) #f))
(define tick (ioj-constructor :tick #(:tick-rate :time-scale) #f))
(define player-ship
  (ioj-constructor :player-ship
    #(:thrust-energy-max :cruise-speed :boost-speed :brake-speed :brake-deceleration
      :emergency-brake-deceleration :turn-rate :roll-level-delay :roll-level-rate
      :response-settling-time :response-damping-ratio :boost-energy-drain :brake-energy-drain
      :energy-recharge :pitch-angle-max :pitch-speed :yaw-angle-max :yaw-speed
      :turn-bank-angle-max :turn-bank-speed :laser :health :laser-mode :laser-trigger-mode) #f))
(define turrets
  (ioj-constructor :turrets
    #(:detection-radius :target-refresh-frequency :laser :max-health) #f))
(define hud (ioj-constructor :hud #(:player-status-update-period :entity-count-update-period) #f))

(define capital-ship-definition
  (ioj-constructor :capital-ship-definition
    #(:launch-point-pattern) #f))
(define turret-definition (ioj-constructor :turret-definition #(:fire-point) #f))
(define entity-definitions (ioj-constructor :entity-definitions #(:capital-ship :turret) #f))
(define entity-geometry
  (ioj-constructor :entity-geometry
    #(:player-ship :capital-ship :fighter :turret :missile :mine :fighter-launch-points
      :fighter-fire-point-distance :player-body :player-left-socket :player-middle-socket
      :player-right-socket) #f))
(define explosion (ioj-constructor :explosion #(:damage :radius) #f))
(define mines (ioj-constructor :mines #(:explosion) #f))
(define missiles
  (ioj-constructor :missiles
    #(:explosion :projectile-speed :lifetime :fire-cooldown) #f))
(define settings
  (ioj-constructor :settings
    #(:entity-definitions :entity-geometry :entity-limits :tick :player-ship :laser-projectiles :mines
      :missiles :capital-ships :fighters :turrets :collision-grid :hud :presentation :starfield)
      #f))

(define gpu-sparks
  (ioj-constructor :gpu-sparks
    #(:capacity :maximum-draw-distance :acceleration :minimum-thickness-pixels :maximum-thickness-pixels
      :maximum-length-pixels) #f))
(define impact-sparks
  (ioj-constructor :impact-sparks
    #(:count :speed :lifetime :size :intensity :spread-angle-degrees :streak-time) #f))
(define laser-projectiles-presentation
  (ioj-constructor :laser-projectiles-presentation
    #(:impact-sparks :min-cull-distance :max-cull-distance) #f))
(define soft-target
  (ioj-constructor :soft-target
    #(:neutral-colour :in-range-colour :acquisition-radius-pixels :retention-radius-pixels
      :centre-tie-radius-pixels :switch-improvement-ratio :range-transition-start-multiplier
      :minimum-radius-pixels :maximum-radius-pixels :bounds-padding-pixels
      :bracket-start-radius-multiplier :opacity :pulse-opacity-boost :pulse-duration
      :fade-out-duration) #f))
(define entity-overlay
  (ioj-constructor :entity-overlay
    #(:background-colour :fill-colour :maximum-range :bar-size-pixels :screen-offset-pixels
      :minimum-bar-scale :maximum-bar-scale :inset-pixels :maximum-inset-height-ratio
      :soft-target) #f))
(define presentation
  (ioj-constructor :presentation
    #(:team-colours :aiming-cursor :collision-visualization :gpu-sparks :player-ship :mine-explosion
      :missile-explosion :laser-projectiles :fighter-debug-locations :turret-debug-entities
      :turrets :fighters :capital-ships :entity-overlay) #f))

(define observer (ioj-constructor :observer #(:max-speed :speed-step) #f))
(define application
  (ioj-constructor :application
    #(:unlock-all-levels :start-levels-paused :print-save-data :frame-log-footer :observer) #f))

(define (with-defaults constructor arguments . defaults)
  (let ((keys ()))
    (do ((args arguments (cddr args))) ((null? args))
      (unless (pair? (cdr args)) (error 'record-error "Missing value for ~S" (car args)))
      (set! keys (cons (car args) keys)))
    (do ((rest defaults (cddr rest))) ((null? rest))
      (unless (memq (car rest) keys)
        (set! arguments (cons (car rest) (cons (cadr rest) arguments)))))
    (apply constructor arguments)))

(define (catalog . args)
  (with-defaults strict-catalog args :levels () :campaigns ()))

(define (entity . args)
  (with-defaults strict-entity args
    :id :none :rotation #(0 0 0) :spawn-time-seconds 0
    :health :none :laser-damage :none :initial-spawn-delay :none :spawn-cooldown :none))

(define (level . args)
  (with-defaults strict-level args
    :description "" :par-time :none :unlock () :player :none :camera :none
    :logic (ioj-logic-record () () 0 () () ())
    :mines () :minefields () :entities ()))

(define (minefield . args)
  (with-defaults strict-minefield args :half-extents #(0 0 0) :radius 0))

(define (video-settings . args)
  (with-defaults strict-video-settings args :resolution :none))
