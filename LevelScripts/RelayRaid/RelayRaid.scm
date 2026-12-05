(export level-definition)

(define defaults (module-ref (import-module "Settings/level-defaults.scm") 'game-settings))
(define units (import-module "Libraries/units.scm"))
(define q (module-ref units 'q))
(define m (module-ref units 'm))
(define level-definition
  (level :id 'relay-raid :title "Relay Raid"
    :description "Bomb the red relay straight ahead to disable its turret and missile platform. The platform overlooks the guarded blue depots to the west. The red factory to the east has an independent supply."
    :player 'pilot
    :relationships (team-relationships (enemies '(blue red)))
    :settings (merge-settings defaults
      (settings :entity-geometry (entity-geometry
        :resource-building-dock-socket (attachment-transform :location '(0 -6500 0)))))
    :entities (list
      (entity :id 'pilot :archetype 'player-fighter :team 'blue
        :position '(0 -280000 5000) :rotation '(0 90 0))

      (entity :id 'red-generator :archetype 'power-node :team 'red
        :position '(80000 0 5000) :power-node-mode 'generator
        :connection-range (q 850 m) :supply-range (q 300 m))
      (entity :id 'red-relay :archetype 'power-node :team 'red
        :position '(0 0 5000) :power-node-mode 'relay :health 300
        :connection-range (q 850 m) :supply-range (q 400 m))
      (entity :id 'red-battery :archetype 'static-turret :team 'red
        :position '(-30000 0 5000) :rotation '(0 -90 0))
      (entity :id 'red-launcher :archetype 'missile-platform :team 'red
        :position '(-20000 18000 5000) :rotation '(0 -125 0))
      (entity :id 'red-factory :archetype 'points-factory :team 'red
        :position '(80000 22000 5000))

      (entity :id 'blue-generator :archetype 'power-node :team 'blue
        :position '(-100000 -90000 10000) :power-node-mode 'generator :supply-range (q 650 m))
      (entity :id 'blue-producer :archetype 'resource-building :team 'blue
        :position '(-125000 -125000 10000) :resource-building-mode 'producer)
      (entity :id 'blue-consumer :archetype 'resource-building :team 'blue
        :position '(-75000 -125000 10000) :resource-building-mode 'consumer)
      (entity :id 'blue-hauler :archetype 'transport :team 'blue
        :position '(-115000 -131500 10000))
      (entity :id 'blue-guard-1 :archetype 'fighter :team 'blue
        :position '(-137000 -138000 18000))
      (entity :id 'blue-guard-2 :archetype 'fighter :team 'blue
        :position '(-130000 -142000 18000))

      (entity :id 'mine-1 :archetype 'mine :position '(35000 -60000 5000))
      (entity :id 'mine-2 :archetype 'mine :position '(42000 -60000 5000))
      (entity :id 'rock :archetype 'asteroid :position '(48000 -60000 5000)))))
