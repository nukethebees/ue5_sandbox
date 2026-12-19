(import "Libraries/generated-constructors.scm"
        aiming-cursor application attachment-transform attack-distance-band audio-settings bright-star
        camera campaign capital-ship-definition capital-ships capital-ships-presentation
        (catalog strict-catalog) collision-grid collision-visualization controls-settings
        dust-lane (entity strict-entity) entity-definitions entity-geometry entity-limits
        entity-overlay explosion explosion-effect fighters fighters-presentation flight-bindings
        galactic-band galactic-core galactic-haze generation gpu-sparks hud impact-sparks laser
        laser-projectiles laser-projectiles-presentation launch-point (level strict-level)
        level-completed mesh-bounds mine (minefield strict-minefield) mines missiles
        nebular-knot observer player-ship player-ship-presentation presentation profile
        profile-metadata resolution score selection settings soft-target space-dust spark-range
        star starfield stellar-cluster team-colours tick turret-definition turrets
        turrets-presentation twinkle user-settings (video-settings strict-video-settings)
        world-aabb)
(import "Libraries/records.scm" ioj-logic-record)

(export aiming-cursor application attachment-transform attack-distance-band audio-settings bright-star
        camera campaign capital-ship-definition capital-ships capital-ships-presentation catalog
        collision-grid collision-visualization controls-settings dust-lane entity
        entity-definitions entity-geometry entity-limits entity-overlay explosion
        explosion-effect fighters fighters-presentation flight-bindings galactic-band
        galactic-core galactic-haze generation gpu-sparks hud impact-sparks laser
        laser-projectiles laser-projectiles-presentation launch-point level level-completed
        mesh-bounds mine minefield mines missiles nebular-knot observer player-ship
        player-ship-presentation presentation profile profile-metadata resolution score
        selection settings soft-target space-dust spark-range star starfield stellar-cluster
        team-colours tick turret-definition turrets turrets-presentation twinkle user-settings
        video-settings world-aabb)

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
    :static-collision () :mines () :minefields () :entities ()))

(define (minefield . args)
  (with-defaults strict-minefield args :half-extents #(0 0 0) :radius 0))

(define (video-settings . args)
  (with-defaults strict-video-settings args :resolution :none))
