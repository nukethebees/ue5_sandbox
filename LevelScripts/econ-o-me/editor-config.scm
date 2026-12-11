(export scene)
(define scene (level
  :id 'econ-o-me
  :title "econ-o-me"
  :description ""
  :player 'bp-testspaceship
  :static-collision (list)
  :entities (list
    (entity
      :id 'bp-testspaceship
      :archetype 'player-fighter
      :team 'blue
      :position '(-71357.31987359142 -143584.4075478628 342527.2440490187))
    (entity
      :id 'power-generator-blue-0
      :archetype 'power-node
      :team 'blue
      :position '(-145310.0 68730.0 230520.0))
    (entity
      :id 'power-relay-blue-0
      :archetype 'power-node
      :team 'blue
      :position '(-199579.18171484955 68730.0 228340.38483063597)
      :power-node-mode 'relay)
    (entity
      :id 'resourcebuilding-blue-0
      :archetype 'resource-building
      :team 'blue
      :position '(-263680.06666855514 69325.20790249109 233056.3110696813)
      :resource-type 'royal-jelly)
    (entity
      :id 'resourcedeposit-0
      :archetype 'resource-deposit
      :position '(-344437.41909903014 -48166.92497651506 251640.0)
      :resource-type 'royal-jelly)
    (entity
      :id 'transport-blue-0
      :archetype 'transport
      :team 'blue
      :position '(-156070.0 111150.0 243270.0))
    (entity
      :id 'transport-blue-1
      :archetype 'transport
      :team 'blue
      :position '(-123636.68196060274 -68682.6036306804 297324.2970873336)))
  :settings (settings)))
