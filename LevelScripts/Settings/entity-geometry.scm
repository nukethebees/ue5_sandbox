(import "Libraries/constructors.scm" (entity-geometry make-entity-geometry) mesh-bounds
  attachment-transform)
(export entity-geometry)
(define entity-geometry (make-entity-geometry
  :player-ship (mesh-bounds
    :centre (float-vector
      -96.9977035522461
      -5.340576171875e-05
      -5.7220458984375e-06)
    :half-extents (float-vector
      173.01498413085938
      185.37841796875
      55.37841033935547))
  :capital-ship (mesh-bounds
    :centre (float-vector
      4786.3125
      0.000244140625
      -1687.3070068359375)
    :half-extents (float-vector
      8918.416015625
      5000.00048828125
      5077.6611328125))
  :fighter (mesh-bounds
    :centre (float-vector
      0.0
      0.0
      0.0)
    :half-extents (float-vector
      1720.65966796875
      1021.2993774414062
      438.31573486328125))
  :turret (mesh-bounds
    :centre (float-vector
      0.0
      0.0
      567.5825805664062)
    :half-extents (float-vector
      335.64892578125
      335.64892578125
      684.3348388671875))
  :missile (mesh-bounds
    :centre (float-vector 0.0 0.0 0.0)
    :half-extents (float-vector 50.0 50.0 50.0))
  :mine (mesh-bounds
    :centre (float-vector
      -0.935302734375
      46.41595458984375
      112.9075698852539)
    :half-extents (float-vector
      313.4729309082031
      313.4744567871094
      136.52490234375))
  :fighter-launch-points (list)
  :fighter-fire-point-distance 1807.2945556640625
  :player-body (attachment-transform
    :location (float-vector
      0.0
      0.0
      0.0)
    :rotation (float-vector
      0.0
      0.0
      0.0
      1.0)
    :scale (float-vector
      1.0
      1.0
      1.0))
  :player-left-socket (attachment-transform
    :location (float-vector
      200.0
      -130.0
      0.0)
    :rotation (float-vector
      3.075042365448884e-15
      -3.774895063202166e-08
      8.146034247147327e-08
      1.0)
    :scale (float-vector
      1.0
      1.0
      1.0))
  :player-middle-socket (attachment-transform
    :location (float-vector
      200.0
      0.0
      0.0)
    :rotation (float-vector
      3.075042365448884e-15
      -3.774895063202166e-08
      8.146034247147327e-08
      1.0)
    :scale (float-vector
      1.0
      1.0
      1.0))
  :player-right-socket (attachment-transform
    :location (float-vector
      200.0
      140.0
      0.0)
    :rotation (float-vector
      3.075042365448884e-15
      -3.774895063202166e-08
      8.146034247147327e-08
      1.0)
    :scale (float-vector
      1.0
      1.0
      1.0))))
