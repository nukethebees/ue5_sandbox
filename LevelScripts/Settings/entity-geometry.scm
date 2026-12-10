(export entity-geometry)
(define entity-geometry (entity-geometry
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
      -129.9999999999983
      0.0)
    :rotation (float-vector
      3.0750422794220998e-15
      -3.7748949743843234e-08
      8.146033980693785e-08
      0.9999999999999958)
    :scale (float-vector
      0.9999999776482583
      0.9999999776482587
      0.9999999776482585))
  :player-middle-socket (attachment-transform
    :location (float-vector
      200.0
      0.0
      0.0)
    :rotation (float-vector
      3.0750422794220998e-15
      -3.7748949743843234e-08
      8.146033980693785e-08
      0.9999999999999958)
    :scale (float-vector
      0.9999999776482583
      0.9999999776482587
      0.9999999776482585))
  :player-right-socket (attachment-transform
    :location (float-vector
      200.0
      139.99999999999815
      0.0)
    :rotation (float-vector
      3.0750422794220998e-15
      -3.7748949743843234e-08
      8.146033980693785e-08
      0.9999999999999958)
    :scale (float-vector
      0.9999999776482583
      0.9999999776482587
      0.9999999776482585))))
