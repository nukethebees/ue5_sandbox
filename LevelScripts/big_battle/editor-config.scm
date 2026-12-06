(export scene)
(define scene (level
  :id 'big-battle
  :title "big_battle"
  :description ""
  :player 'bp-testspaceship
  :static-collision (list)
  :entities (list
    (entity
      :id 'power-generator-red-1
      :archetype 'power-node
      :team 'red
      :position '(278030 -154140 2469.999999999942)
      :power-node-mode 'generator)
    (entity
      :id 'power-generator-red-2
      :archetype 'power-node
      :team 'red
      :position '(257150 -166660 15949.999999999942)
      :power-node-mode 'generator)
    (entity
      :id 'power-generator-red-3
      :archetype 'power-node
      :team 'red
      :position '(279910 -169590 33039.99999999994)
      :power-node-mode 'generator)
    (entity
      :id 'power-generator-red-4
      :archetype 'power-node
      :team 'red
      :position '(261320 -147010 33039.99999999994)
      :power-node-mode 'generator)
    (entity
      :id 'red-hub-generator
      :archetype 'power-node
      :team 'red
      :position '(140000 -442000 60000)
      :power-node-mode 'generator)
    (entity
      :id 'red-honey-relay
      :archetype 'power-node
      :team 'red
      :position '(100000 -460000 60000)
      :power-node-mode 'relay)
    (entity
      :id 'red-pollen-relay
      :archetype 'power-node
      :team 'red
      :position '(180000 -460000 60000)
      :power-node-mode 'relay)
    (entity
      :id 'red-satellite-generator
      :archetype 'power-node
      :team 'red
      :position '(-1280000 -672000 70000)
      :power-node-mode 'generator)
    (entity
      :id 'red-wax-relay
      :archetype 'power-node
      :team 'red
      :position '(-1320000 -690000 70000)
      :power-node-mode 'relay)
    (entity
      :id 'red-royal-jelly-relay
      :archetype 'power-node
      :team 'red
      :position '(-1240000 -690000 70000)
      :power-node-mode 'relay)
    (entity
      :id 'blue-hub-generator
      :archetype 'power-node
      :team 'blue
      :position '(730000 868000 160000)
      :power-node-mode 'generator)
    (entity
      :id 'blue-honey-relay
      :archetype 'power-node
      :team 'blue
      :position '(690000 850000 160000)
      :power-node-mode 'relay)
    (entity
      :id 'blue-pollen-relay
      :archetype 'power-node
      :team 'blue
      :position '(770000 850000 160000)
      :power-node-mode 'relay)
    (entity
      :id 'blue-satellite-generator
      :archetype 'power-node
      :team 'blue
      :position '(750000 1238000 200000)
      :power-node-mode 'generator)
    (entity
      :id 'blue-wax-relay
      :archetype 'power-node
      :team 'blue
      :position '(710000 1220000 200000)
      :power-node-mode 'relay)
    (entity
      :id 'blue-royal-jelly-relay
      :archetype 'power-node
      :team 'blue
      :position '(790000 1220000 200000)
      :power-node-mode 'relay)
    (entity
      :id 'green-hub-generator
      :archetype 'power-node
      :team 'green
      :position '(-220000 438000 60000)
      :power-node-mode 'generator)
    (entity
      :id 'green-honey-relay
      :archetype 'power-node
      :team 'green
      :position '(-260000 420000 60000)
      :power-node-mode 'relay)
    (entity
      :id 'green-pollen-relay
      :archetype 'power-node
      :team 'green
      :position '(-180000 420000 60000)
      :power-node-mode 'relay)
    (entity
      :id 'green-satellite-generator
      :archetype 'power-node
      :team 'green
      :position '(-1250000 788000 70000)
      :power-node-mode 'generator)
    (entity
      :id 'green-wax-relay
      :archetype 'power-node
      :team 'green
      :position '(-1290000 770000 70000)
      :power-node-mode 'relay)
    (entity
      :id 'green-royal-jelly-relay
      :archetype 'power-node
      :team 'green
      :position '(-1210000 770000 70000)
      :power-node-mode 'relay)
    (entity
      :id 'magenta-hub-generator
      :archetype 'power-node
      :team 'magenta
      :position '(790000 -822000 150000)
      :power-node-mode 'generator)
    (entity
      :id 'magenta-honey-relay
      :archetype 'power-node
      :team 'magenta
      :position '(750000 -840000 150000)
      :power-node-mode 'relay)
    (entity
      :id 'magenta-pollen-relay
      :archetype 'power-node
      :team 'magenta
      :position '(830000 -840000 150000)
      :power-node-mode 'relay)
    (entity
      :id 'magenta-satellite-generator
      :archetype 'power-node
      :team 'magenta
      :position '(780000 -1202000 200000)
      :power-node-mode 'generator)
    (entity
      :id 'magenta-wax-relay
      :archetype 'power-node
      :team 'magenta
      :position '(740000 -1220000 200000)
      :power-node-mode 'relay)
    (entity
      :id 'magenta-royal-jelly-relay
      :archetype 'power-node
      :team 'magenta
      :position '(820000 -1220000 200000)
      :power-node-mode 'relay)
    (entity
      :id 'bp-testspaceship
      :archetype 'player-fighter
      :team 'white
      :position '(-196590.0 48450.0 0.0))
    (entity
      :id 'capitalship-blue-0
      :archetype 'capital-ship
      :team 'blue
      :position '(731170.0 622950.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-blue-1
      :archetype 'capital-ship
      :team 'blue
      :position '(702380.0 554930.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-blue-2
      :archetype 'capital-ship
      :team 'blue
      :position '(764950.0 579840.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-blue-3
      :archetype 'capital-ship
      :team 'blue
      :position '(736160.0 511820.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-blue-4
      :archetype 'capital-ship
      :team 'blue
      :position '(796670.0 542250.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-blue-5
      :archetype 'capital-ship
      :team 'blue
      :position '(767880.0 474230.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-blue-6
      :archetype 'capital-ship
      :team 'blue
      :position '(818940.0 500740.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-blue-7
      :archetype 'capital-ship
      :team 'blue
      :position '(790150.0 432720.0 155150.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-green-0
      :archetype 'capital-ship
      :team 'green
      :position '(-8390.0 217420.0 0.0)
      :rotation '(2.28606185807889e-14 49.999999999998984 1.0075417770579345e-14))
    (entity
      :id 'capitalship-green-1
      :archetype 'capital-ship
      :team 'green
      :position '(5890.0 243240.0 0.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-green-2
      :archetype 'capital-ship
      :team 'green
      :position '(6300.0 273340.0 0.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-0
      :archetype 'capital-ship
      :team 'magenta
      :position '(765580.0 -641670.0 74290.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-1
      :archetype 'capital-ship
      :team 'magenta
      :position '(731060.0 -726460.0 74290.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-2
      :archetype 'capital-ship
      :team 'magenta
      :position '(649210.0 -762420.0 74289.99999999994)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-3
      :archetype 'capital-ship
      :team 'magenta
      :position '(683730.0 -677630.0 74289.99999999994)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-4
      :archetype 'capital-ship
      :team 'magenta
      :position '(649210.0 -762420.0 164680.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-5
      :archetype 'capital-ship
      :team 'magenta
      :position '(683730.0 -677630.0 164680.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-6
      :archetype 'capital-ship
      :team 'magenta
      :position '(791260.0 -773340.0 164680.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-7
      :archetype 'capital-ship
      :team 'magenta
      :position '(825780.0 -688550.0 164680.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-0
      :archetype 'capital-ship
      :team 'red
      :position '(176790.0 -264260.0 0.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-1
      :archetype 'capital-ship
      :team 'red
      :position '(211310.0 -226160.0 0.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-2
      :archetype 'capital-ship
      :team 'red
      :position '(221050.0 -307550.0 0.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-3
      :archetype 'capital-ship
      :team 'red
      :position '(255570.0 -269450.0 0.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-4
      :archetype 'capital-ship
      :team 'red
      :position '(221050.0 -312970.0 43970.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-5
      :archetype 'capital-ship
      :team 'red
      :position '(255570.0 -274870.0 43970.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-6
      :archetype 'capital-ship
      :team 'red
      :position '(1427050.0 105610.0 43970.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'fighter-blue-0
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 599600.0 159290.0))
    (entity
      :id 'fighter-blue-1
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 588860.0 159290.0))
    (entity
      :id 'fighter-blue-10
      :archetype 'fighter
      :team 'blue
      :position '(-150239.99999999997 -210050.0 28080.0))
    (entity
      :id 'fighter-blue-11
      :archetype 'fighter
      :team 'blue
      :position '(-149749.99999999997 -198110.0 28080.0))
    (entity
      :id 'fighter-blue-12
      :archetype 'fighter
      :team 'blue
      :position '(-159839.99999999997 -203350.0 28080.0))
    (entity
      :id 'fighter-blue-13
      :archetype 'fighter
      :team 'blue
      :position '(-159109.99999999997 -190600.0 28080.0))
    (entity
      :id 'fighter-blue-14
      :archetype 'fighter
      :team 'blue
      :position '(-138269.99999999997 -216660.0 45690.0))
    (entity
      :id 'fighter-blue-15
      :archetype 'fighter
      :team 'blue
      :position '(-139319.99999999997 -204980.0 45690.0))
    (entity
      :id 'fighter-blue-16
      :archetype 'fighter
      :team 'blue
      :position '(-139989.99999999997 -194240.0 45690.0))
    (entity
      :id 'fighter-blue-17
      :archetype 'fighter
      :team 'blue
      :position '(-150239.99999999997 -210050.0 45690.0))
    (entity
      :id 'fighter-blue-18
      :archetype 'fighter
      :team 'blue
      :position '(-149749.99999999997 -198110.0 45690.0))
    (entity
      :id 'fighter-blue-19
      :archetype 'fighter
      :team 'blue
      :position '(-139319.99999999997 -204980.0 10190.0))
    (entity
      :id 'fighter-blue-2
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 159290.0))
    (entity
      :id 'fighter-blue-20
      :archetype 'fighter
      :team 'blue
      :position '(-159839.99999999997 -203350.0 45690.0))
    (entity
      :id 'fighter-blue-21
      :archetype 'fighter
      :team 'blue
      :position '(-159109.99999999997 -190600.0 45690.0))
    (entity
      :id 'fighter-blue-22
      :archetype 'fighter
      :team 'blue
      :position '(-138269.99999999997 -216660.0 10190.0))
    (entity
      :id 'fighter-blue-23
      :archetype 'fighter
      :team 'blue
      :position '(-150239.99999999997 -210050.0 10190.0))
    (entity
      :id 'fighter-blue-24
      :archetype 'fighter
      :team 'blue
      :position '(-149749.99999999997 -198110.0 10190.0))
    (entity
      :id 'fighter-blue-25
      :archetype 'fighter
      :team 'blue
      :position '(-159839.99999999997 -203350.0 10190.0))
    (entity
      :id 'fighter-blue-26
      :archetype 'fighter
      :team 'blue
      :position '(-159109.99999999997 -190600.0 10190.0))
    (entity
      :id 'fighter-blue-27
      :archetype 'fighter
      :team 'blue
      :position '(-138269.99999999997 -216660.0 28080.0))
    (entity
      :id 'fighter-blue-28
      :archetype 'fighter
      :team 'blue
      :position '(-139319.99999999997 -204980.0 28080.0))
    (entity
      :id 'fighter-blue-29
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 197430.0))
    (entity
      :id 'fighter-blue-3
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 583790.0 159290.0))
    (entity
      :id 'fighter-blue-30
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 603240.0 179540.0))
    (entity
      :id 'fighter-blue-31
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 590490.0 179540.0))
    (entity
      :id 'fighter-blue-32
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 595730.0 179540.0))
    (entity
      :id 'fighter-blue-33
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 599600.0 179540.0))
    (entity
      :id 'fighter-blue-34
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 583790.0 179540.0))
    (entity
      :id 'fighter-blue-35
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 588860.0 179540.0))
    (entity
      :id 'fighter-blue-36
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 179540.0))
    (entity
      :id 'fighter-blue-37
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 209640.0))
    (entity
      :id 'fighter-blue-38
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 603240.0 191750.0))
    (entity
      :id 'fighter-blue-39
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 590490.0 191750.0))
    (entity
      :id 'fighter-blue-4
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 595730.0 159290.0))
    (entity
      :id 'fighter-blue-40
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 595730.0 191750.0))
    (entity
      :id 'fighter-blue-41
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 599600.0 191750.0))
    (entity
      :id 'fighter-blue-42
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 583790.0 191750.0))
    (entity
      :id 'fighter-blue-43
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 588860.0 191750.0))
    (entity
      :id 'fighter-blue-44
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 191750.0))
    (entity
      :id 'fighter-blue-45
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 219490.0))
    (entity
      :id 'fighter-blue-46
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 603240.0 201600.0))
    (entity
      :id 'fighter-blue-47
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 590490.0 201600.0))
    (entity
      :id 'fighter-blue-48
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 595730.0 201600.0))
    (entity
      :id 'fighter-blue-49
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 599600.0 201600.0))
    (entity
      :id 'fighter-blue-5
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 590490.0 159290.0))
    (entity
      :id 'fighter-blue-50
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 583790.0 201600.0))
    (entity
      :id 'fighter-blue-51
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 588860.0 201600.0))
    (entity
      :id 'fighter-blue-52
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 201600.0))
    (entity
      :id 'fighter-blue-53
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 219490.0))
    (entity
      :id 'fighter-blue-54
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 209640.0))
    (entity
      :id 'fighter-blue-55
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 639100.0 201600.0))
    (entity
      :id 'fighter-blue-56
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 651850.0 201600.0))
    (entity
      :id 'fighter-blue-57
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 632400.0 201600.0))
    (entity
      :id 'fighter-blue-58
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 644340.0 201600.0))
    (entity
      :id 'fighter-blue-59
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 201600.0))
    (entity
      :id 'fighter-blue-6
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 603240.0 159290.0))
    (entity
      :id 'fighter-blue-60
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 637470.0 201600.0))
    (entity
      :id 'fighter-blue-61
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 648210.0 201600.0))
    (entity
      :id 'fighter-blue-62
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 197430.0))
    (entity
      :id 'fighter-blue-63
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 639100.0 191750.0))
    (entity
      :id 'fighter-blue-64
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 651850.0 191750.0))
    (entity
      :id 'fighter-blue-65
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 632400.0 191750.0))
    (entity
      :id 'fighter-blue-66
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 644340.0 191750.0))
    (entity
      :id 'fighter-blue-67
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 191750.0))
    (entity
      :id 'fighter-blue-68
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 637470.0 191750.0))
    (entity
      :id 'fighter-blue-69
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 648210.0 191750.0))
    (entity
      :id 'fighter-blue-7
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 577180.0 177180.0))
    (entity
      :id 'fighter-blue-70
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 639100.0 179540.0))
    (entity
      :id 'fighter-blue-71
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 651850.0 179540.0))
    (entity
      :id 'fighter-blue-72
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 632400.0 179540.0))
    (entity
      :id 'fighter-blue-73
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 644340.0 179540.0))
    (entity
      :id 'fighter-blue-74
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 179540.0))
    (entity
      :id 'fighter-blue-75
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 637470.0 179540.0))
    (entity
      :id 'fighter-blue-76
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 177180.0))
    (entity
      :id 'fighter-blue-77
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 648210.0 179540.0))
    (entity
      :id 'fighter-blue-78
      :archetype 'fighter
      :team 'blue
      :position '(560560.0 639100.0 159290.0))
    (entity
      :id 'fighter-blue-79
      :archetype 'fighter
      :team 'blue
      :position '(561290.0 651850.0 159290.0))
    (entity
      :id 'fighter-blue-8
      :archetype 'fighter
      :team 'blue
      :position '(-139989.99999999997 -194240.0 10190.0))
    (entity
      :id 'fighter-blue-80
      :archetype 'fighter
      :team 'blue
      :position '(570160.0 632400.0 159290.0))
    (entity
      :id 'fighter-blue-81
      :archetype 'fighter
      :team 'blue
      :position '(570650.0 644340.0 159290.0))
    (entity
      :id 'fighter-blue-82
      :archetype 'fighter
      :team 'blue
      :position '(582130.0 625790.0 159290.0))
    (entity
      :id 'fighter-blue-83
      :archetype 'fighter
      :team 'blue
      :position '(581080.0 637470.0 159290.0))
    (entity
      :id 'fighter-blue-84
      :archetype 'fighter
      :team 'blue
      :position '(580410.0 648210.0 159290.0))
    (entity
      :id 'fighter-blue-9
      :archetype 'fighter
      :team 'blue
      :position '(-139989.99999999997 -194240.0 28080.0))
    (entity
      :id 'fighter-green-0
      :archetype 'fighter
      :team 'green
      :position '(-40370.0 142770.0 5810.0))
    (entity
      :id 'fighter-green-1
      :archetype 'fighter
      :team 'green
      :position '(-40370.0 142770.0 23700.0))
    (entity
      :id 'fighter-green-10
      :archetype 'fighter
      :team 'green
      :position '(-50130.0 138900.0 41310.0))
    (entity
      :id 'fighter-green-11
      :archetype 'fighter
      :team 'green
      :position '(-39700.0 132030.0 5810.000000000004))
    (entity
      :id 'fighter-green-12
      :archetype 'fighter
      :team 'green
      :position '(-60220.0 133660.0 41310.0))
    (entity
      :id 'fighter-green-13
      :archetype 'fighter
      :team 'green
      :position '(-59490.0 146410.0 41310.0))
    (entity
      :id 'fighter-green-14
      :archetype 'fighter
      :team 'green
      :position '(-38650.0 120350.0 5810.0))
    (entity
      :id 'fighter-green-15
      :archetype 'fighter
      :team 'green
      :position '(-50620.0 126960.0 5810.0))
    (entity
      :id 'fighter-green-16
      :archetype 'fighter
      :team 'green
      :position '(-50130.0 138900.0 5810.0))
    (entity
      :id 'fighter-green-17
      :archetype 'fighter
      :team 'green
      :position '(-60220.0 133660.0 5810.0))
    (entity
      :id 'fighter-green-18
      :archetype 'fighter
      :team 'green
      :position '(-59490.0 146410.0 5810.0))
    (entity
      :id 'fighter-green-19
      :archetype 'fighter
      :team 'green
      :position '(-38650.0 120350.0 23700.0))
    (entity
      :id 'fighter-green-2
      :archetype 'fighter
      :team 'green
      :position '(-50620.0 126960.0 23700.0))
    (entity
      :id 'fighter-green-20
      :archetype 'fighter
      :team 'green
      :position '(-39700.0 132030.0 23700.0))
    (entity
      :id 'fighter-green-3
      :archetype 'fighter
      :team 'green
      :position '(-50130.0 138900.0 23700.0))
    (entity
      :id 'fighter-green-4
      :archetype 'fighter
      :team 'green
      :position '(-60220.0 133660.0 23700.0))
    (entity
      :id 'fighter-green-5
      :archetype 'fighter
      :team 'green
      :position '(-59490.0 146410.0 23700.0))
    (entity
      :id 'fighter-green-6
      :archetype 'fighter
      :team 'green
      :position '(-38650.0 120350.0 41310.0))
    (entity
      :id 'fighter-green-7
      :archetype 'fighter
      :team 'green
      :position '(-39700.0 132030.0 41310.0))
    (entity
      :id 'fighter-green-8
      :archetype 'fighter
      :team 'green
      :position '(-40370.0 142770.0 41310.0))
    (entity
      :id 'fighter-green-9
      :archetype 'fighter
      :team 'green
      :position '(-50620.0 126960.0 41310.0))
    (entity
      :id 'fighter-red-0
      :archetype 'fighter
      :team 'red
      :position '(-139990.0 -250490.0 5810.0))
    (entity
      :id 'fighter-red-1
      :archetype 'fighter
      :team 'red
      :position '(-139990.0 -250490.0 23700.0))
    (entity
      :id 'fighter-red-10
      :archetype 'fighter
      :team 'red
      :position '(-149750.0 -254360.0 41310.0))
    (entity
      :id 'fighter-red-11
      :archetype 'fighter
      :team 'red
      :position '(-139320.0 -261230.0 5810.0))
    (entity
      :id 'fighter-red-12
      :archetype 'fighter
      :team 'red
      :position '(-159840.0 -259600.0 41310.0))
    (entity
      :id 'fighter-red-13
      :archetype 'fighter
      :team 'red
      :position '(-159110.0 -246850.0 41310.0))
    (entity
      :id 'fighter-red-14
      :archetype 'fighter
      :team 'red
      :position '(-138270.0 -272910.0 5810.0))
    (entity
      :id 'fighter-red-15
      :archetype 'fighter
      :team 'red
      :position '(-150240.0 -266300.0 5810.0))
    (entity
      :id 'fighter-red-16
      :archetype 'fighter
      :team 'red
      :position '(-149750.0 -254360.0 5810.0))
    (entity
      :id 'fighter-red-17
      :archetype 'fighter
      :team 'red
      :position '(-159840.0 -259600.0 5810.0))
    (entity
      :id 'fighter-red-18
      :archetype 'fighter
      :team 'red
      :position '(-159110.0 -246850.0 5810.0))
    (entity
      :id 'fighter-red-19
      :archetype 'fighter
      :team 'red
      :position '(-138270.0 -272910.0 23700.0))
    (entity
      :id 'fighter-red-2
      :archetype 'fighter
      :team 'red
      :position '(-150240.0 -266300.0 23700.0))
    (entity
      :id 'fighter-red-20
      :archetype 'fighter
      :team 'red
      :position '(-139320.0 -261230.0 23700.0))
    (entity
      :id 'fighter-red-3
      :archetype 'fighter
      :team 'red
      :position '(-149750.0 -254360.0 23700.0))
    (entity
      :id 'fighter-red-4
      :archetype 'fighter
      :team 'red
      :position '(-159840.0 -259600.0 23700.0))
    (entity
      :id 'fighter-red-5
      :archetype 'fighter
      :team 'red
      :position '(-159110.0 -246850.0 23700.0))
    (entity
      :id 'fighter-red-6
      :archetype 'fighter
      :team 'red
      :position '(-138270.0 -272910.0 41310.0))
    (entity
      :id 'fighter-red-7
      :archetype 'fighter
      :team 'red
      :position '(-139320.0 -261230.0 41310.0))
    (entity
      :id 'fighter-red-8
      :archetype 'fighter
      :team 'red
      :position '(-139990.0 -250490.0 41310.0))
    (entity
      :id 'fighter-red-9
      :archetype 'fighter
      :team 'red
      :position '(-150240.0 -266300.0 41310.0))
    (entity
      :id 'fighter-yellow-0
      :archetype 'fighter
      :team 'yellow
      :position '(715200.0 -76200.0 41310.0))
    (entity
      :id 'fighter-yellow-1
      :archetype 'fighter
      :team 'yellow
      :position '(714470.0 -88950.0 41310.0))
    (entity
      :id 'fighter-yellow-10
      :archetype 'fighter
      :team 'yellow
      :position '(724070.0 -95650.0 23700.0))
    (entity
      :id 'fighter-yellow-11
      :archetype 'fighter
      :team 'yellow
      :position '(734990.0 -90580.0 23700.0))
    (entity
      :id 'fighter-yellow-12
      :archetype 'fighter
      :team 'yellow
      :position '(736040.0 -102260.0 23700.0))
    (entity
      :id 'fighter-yellow-13
      :archetype 'fighter
      :team 'yellow
      :position '(724560.0 -83710.0 5810.0))
    (entity
      :id 'fighter-yellow-14
      :archetype 'fighter
      :team 'yellow
      :position '(734320.0 -79840.0 5810.0))
    (entity
      :id 'fighter-yellow-15
      :archetype 'fighter
      :team 'yellow
      :position '(724070.0 -95650.0 5810.0))
    (entity
      :id 'fighter-yellow-16
      :archetype 'fighter
      :team 'yellow
      :position '(736040.0 -102260.0 5810.0))
    (entity
      :id 'fighter-yellow-17
      :archetype 'fighter
      :team 'yellow
      :position '(753620.0 -70490.0 41310.0))
    (entity
      :id 'fighter-yellow-18
      :archetype 'fighter
      :team 'yellow
      :position '(752890.0 -83240.0 41310.0))
    (entity
      :id 'fighter-yellow-19
      :archetype 'fighter
      :team 'yellow
      :position '(762980.0 -78000.0 41310.0))
    (entity
      :id 'fighter-yellow-2
      :archetype 'fighter
      :team 'yellow
      :position '(724560.0 -83710.0 41310.0))
    (entity
      :id 'fighter-yellow-20
      :archetype 'fighter
      :team 'yellow
      :position '(772740.0 -74130.0 41310.0))
    (entity
      :id 'fighter-yellow-21
      :archetype 'fighter
      :team 'yellow
      :position '(762490.0 -89940.0 41310.0))
    (entity
      :id 'fighter-yellow-22
      :archetype 'fighter
      :team 'yellow
      :position '(773410.0 -84870.0 41310.0))
    (entity
      :id 'fighter-yellow-23
      :archetype 'fighter
      :team 'yellow
      :position '(753620.0 -70490.0 23700.0))
    (entity
      :id 'fighter-yellow-24
      :archetype 'fighter
      :team 'yellow
      :position '(774460.0 -96550.0 41310.0))
    (entity
      :id 'fighter-yellow-25
      :archetype 'fighter
      :team 'yellow
      :position '(762980.0 -78000.0 23700.0))
    (entity
      :id 'fighter-yellow-26
      :archetype 'fighter
      :team 'yellow
      :position '(772740.0 -74130.0 23700.0))
    (entity
      :id 'fighter-yellow-27
      :archetype 'fighter
      :team 'yellow
      :position '(762490.0 -89940.0 23700.0))
    (entity
      :id 'fighter-yellow-28
      :archetype 'fighter
      :team 'yellow
      :position '(773410.0 -84870.0 23700.0))
    (entity
      :id 'fighter-yellow-29
      :archetype 'fighter
      :team 'yellow
      :position '(774460.0 -96550.0 23700.0))
    (entity
      :id 'fighter-yellow-3
      :archetype 'fighter
      :team 'yellow
      :position '(734320.0 -79840.0 41310.0))
    (entity
      :id 'fighter-yellow-30
      :archetype 'fighter
      :team 'yellow
      :position '(762980.0 -78000.0 5810.0))
    (entity
      :id 'fighter-yellow-31
      :archetype 'fighter
      :team 'yellow
      :position '(772740.0 -74130.0 5810.0))
    (entity
      :id 'fighter-yellow-32
      :archetype 'fighter
      :team 'yellow
      :position '(762490.0 -89940.0 5810.0))
    (entity
      :id 'fighter-yellow-33
      :archetype 'fighter
      :team 'yellow
      :position '(774460.0 -96550.0 5810.0))
    (entity
      :id 'fighter-yellow-34
      :archetype 'fighter
      :team 'yellow
      :position '(753240.0 -119940.0 41310.0))
    (entity
      :id 'fighter-yellow-35
      :archetype 'fighter
      :team 'yellow
      :position '(752510.0 -132690.0 41310.0))
    (entity
      :id 'fighter-yellow-36
      :archetype 'fighter
      :team 'yellow
      :position '(762600.0 -127450.0 41310.0))
    (entity
      :id 'fighter-yellow-37
      :archetype 'fighter
      :team 'yellow
      :position '(772360.0 -123580.0 41310.0))
    (entity
      :id 'fighter-yellow-38
      :archetype 'fighter
      :team 'yellow
      :position '(762110.0 -139390.0 41310.0))
    (entity
      :id 'fighter-yellow-39
      :archetype 'fighter
      :team 'yellow
      :position '(773030.0 -134320.0 41310.0))
    (entity
      :id 'fighter-yellow-4
      :archetype 'fighter
      :team 'yellow
      :position '(724070.0 -95650.0 41310.0))
    (entity
      :id 'fighter-yellow-40
      :archetype 'fighter
      :team 'yellow
      :position '(753240.0 -119940.0 23700.0))
    (entity
      :id 'fighter-yellow-41
      :archetype 'fighter
      :team 'yellow
      :position '(774080.0 -146000.0 41310.0))
    (entity
      :id 'fighter-yellow-42
      :archetype 'fighter
      :team 'yellow
      :position '(762600.0 -127450.0 23700.0))
    (entity
      :id 'fighter-yellow-43
      :archetype 'fighter
      :team 'yellow
      :position '(772360.0 -123580.0 23700.0))
    (entity
      :id 'fighter-yellow-44
      :archetype 'fighter
      :team 'yellow
      :position '(762110.0 -139390.0 23700.0))
    (entity
      :id 'fighter-yellow-45
      :archetype 'fighter
      :team 'yellow
      :position '(773030.0 -134320.0 23700.0))
    (entity
      :id 'fighter-yellow-46
      :archetype 'fighter
      :team 'yellow
      :position '(774080.0 -146000.0 23700.0))
    (entity
      :id 'fighter-yellow-47
      :archetype 'fighter
      :team 'yellow
      :position '(762600.0 -127450.0 5810.0))
    (entity
      :id 'fighter-yellow-48
      :archetype 'fighter
      :team 'yellow
      :position '(772360.0 -123580.0 5810.0))
    (entity
      :id 'fighter-yellow-49
      :archetype 'fighter
      :team 'yellow
      :position '(762110.0 -139390.0 5810.0))
    (entity
      :id 'fighter-yellow-5
      :archetype 'fighter
      :team 'yellow
      :position '(734990.0 -90580.0 41310.0))
    (entity
      :id 'fighter-yellow-50
      :archetype 'fighter
      :team 'yellow
      :position '(774080.0 -146000.0 5810.0))
    (entity
      :id 'fighter-yellow-51
      :archetype 'fighter
      :team 'yellow
      :position '(710630.0 -121840.0 41310.0))
    (entity
      :id 'fighter-yellow-52
      :archetype 'fighter
      :team 'yellow
      :position '(709900.0 -134590.0 41310.0))
    (entity
      :id 'fighter-yellow-53
      :archetype 'fighter
      :team 'yellow
      :position '(719990.0 -129350.0 41310.0))
    (entity
      :id 'fighter-yellow-54
      :archetype 'fighter
      :team 'yellow
      :position '(729750.0 -125480.0 41310.0))
    (entity
      :id 'fighter-yellow-55
      :archetype 'fighter
      :team 'yellow
      :position '(719500.0 -141290.0 41310.0))
    (entity
      :id 'fighter-yellow-56
      :archetype 'fighter
      :team 'yellow
      :position '(730420.0 -136220.0 41310.0))
    (entity
      :id 'fighter-yellow-57
      :archetype 'fighter
      :team 'yellow
      :position '(710630.0 -121840.0 23700.0))
    (entity
      :id 'fighter-yellow-58
      :archetype 'fighter
      :team 'yellow
      :position '(731470.0 -147900.0 41310.0))
    (entity
      :id 'fighter-yellow-59
      :archetype 'fighter
      :team 'yellow
      :position '(719990.0 -129350.0 23700.0))
    (entity
      :id 'fighter-yellow-6
      :archetype 'fighter
      :team 'yellow
      :position '(715200.0 -76200.0 23700.0))
    (entity
      :id 'fighter-yellow-60
      :archetype 'fighter
      :team 'yellow
      :position '(729750.0 -125480.0 23700.0))
    (entity
      :id 'fighter-yellow-61
      :archetype 'fighter
      :team 'yellow
      :position '(719500.0 -141290.0 23700.0))
    (entity
      :id 'fighter-yellow-62
      :archetype 'fighter
      :team 'yellow
      :position '(730420.0 -136220.0 23700.0))
    (entity
      :id 'fighter-yellow-63
      :archetype 'fighter
      :team 'yellow
      :position '(731470.0 -147900.0 23700.0))
    (entity
      :id 'fighter-yellow-64
      :archetype 'fighter
      :team 'yellow
      :position '(719990.0 -129350.0 5810.0))
    (entity
      :id 'fighter-yellow-65
      :archetype 'fighter
      :team 'yellow
      :position '(729750.0 -125480.0 5810.0))
    (entity
      :id 'fighter-yellow-66
      :archetype 'fighter
      :team 'yellow
      :position '(719500.0 -141290.0 5810.0))
    (entity
      :id 'fighter-yellow-67
      :archetype 'fighter
      :team 'yellow
      :position '(731470.0 -147900.0 5810.0))
    (entity
      :id 'fighter-yellow-7
      :archetype 'fighter
      :team 'yellow
      :position '(736040.0 -102260.0 41310.0))
    (entity
      :id 'fighter-yellow-8
      :archetype 'fighter
      :team 'yellow
      :position '(724560.0 -83710.0 23700.0))
    (entity
      :id 'fighter-yellow-9
      :archetype 'fighter
      :team 'yellow
      :position '(734320.0 -79840.0 23700.0))
    (entity
      :id 'power-generator-red-0
      :archetype 'power-node
      :team 'red
      :position '(248740.0 -149260.0 2469.9999999999272))
    (entity
      :id 'repaircraft-blue-0
      :archetype 'repair-craft
      :team 'blue
      :position '(813700.0 500950.0 110450.0))
    (entity
      :id 'repaircraft-blue-1
      :archetype 'repair-craft
      :team 'blue
      :position '(770210.0 397670.0 110450.0))
    (entity
      :id 'repaircraft-blue-2
      :archetype 'repair-craft
      :team 'blue
      :position '(873290.0 490700.0 110450.0))
    (entity
      :id 'repaircraft-blue-3
      :archetype 'repair-craft
      :team 'blue
      :position '(837670.0 501000.0 110450.0))
    (entity
      :id 'repaircraft-magenta-0
      :archetype 'repair-craft
      :team 'magenta
      :position '(734580.0 -683310.0 110450.0))
    (entity
      :id 'repaircraft-magenta-1
      :archetype 'repair-craft
      :team 'magenta
      :position '(691090.0 -786590.0 110450.0))
    (entity
      :id 'repaircraft-magenta-2
      :archetype 'repair-craft
      :team 'magenta
      :position '(858530.0 -781790.0 110450.0))
    (entity
      :id 'repaircraft-magenta-3
      :archetype 'repair-craft
      :team 'magenta
      :position '(758550.0 -683260.0 110450.0))
    (entity
      :id 'turret-beam-red-0
      :archetype 'static-turret
      :team 'red
      :position '(248740.0 -149260.0 -530.0000000000728)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-1
      :archetype 'static-turret
      :team 'red
      :position '(257150.0 -166660.0 -530.0000000000437)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-10
      :archetype 'static-turret
      :team 'red
      :position '(278030.0 -154140.0 -530.0000000000582)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-11
      :archetype 'static-turret
      :team 'red
      :position '(279910.0 -169590.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-12
      :archetype 'static-turret
      :team 'red
      :position '(278030.0 -154140.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-13
      :archetype 'static-turret
      :team 'red
      :position '(263450.0 -161810.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-14
      :archetype 'static-turret
      :team 'red
      :position '(267580.0 -155320.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-15
      :archetype 'static-turret
      :team 'red
      :position '(257150.0 -166660.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-16
      :archetype 'static-turret
      :team 'red
      :position '(258430.0 -153560.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-17
      :archetype 'static-turret
      :team 'red
      :position '(253650.0 -160180.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-18
      :archetype 'static-turret
      :team 'red
      :position '(261320.0 -147010.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-19
      :archetype 'static-turret
      :team 'red
      :position '(252750.0 -143740.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-2
      :archetype 'static-turret
      :team 'red
      :position '(253650.0 -160180.0 -530.0000000000509)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-20
      :archetype 'static-turret
      :team 'red
      :position '(248740.0 -149260.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-21
      :archetype 'static-turret
      :team 'red
      :position '(246830.0 -142040.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-22
      :archetype 'static-turret
      :team 'red
      :position '(279910.0 -169590.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-23
      :archetype 'static-turret
      :team 'red
      :position '(278030.0 -154140.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-24
      :archetype 'static-turret
      :team 'red
      :position '(263450.0 -161810.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-25
      :archetype 'static-turret
      :team 'red
      :position '(267580.0 -155320.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-26
      :archetype 'static-turret
      :team 'red
      :position '(257150.0 -166660.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-27
      :archetype 'static-turret
      :team 'red
      :position '(258430.0 -153560.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-28
      :archetype 'static-turret
      :team 'red
      :position '(253650.0 -160180.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-29
      :archetype 'static-turret
      :team 'red
      :position '(261320.0 -147010.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-3
      :archetype 'static-turret
      :team 'red
      :position '(246830.0 -142040.0 -530.0000000000655)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-30
      :archetype 'static-turret
      :team 'red
      :position '(252750.0 -143740.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-31
      :archetype 'static-turret
      :team 'red
      :position '(248740.0 -149260.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-32
      :archetype 'static-turret
      :team 'red
      :position '(246830.0 -142040.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-4
      :archetype 'static-turret
      :team 'red
      :position '(252750.0 -143740.0 -530.0000000000437)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-5
      :archetype 'static-turret
      :team 'red
      :position '(258430.0 -153560.0 -530.0000000000582)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-6
      :archetype 'static-turret
      :team 'red
      :position '(263450.0 -161810.0 -530.0000000000655)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-7
      :archetype 'static-turret
      :team 'red
      :position '(267580.0 -155320.0 -530.0000000000582)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-8
      :archetype 'static-turret
      :team 'red
      :position '(261320.0 -147010.0 -530.0000000000582)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-9
      :archetype 'static-turret
      :team 'red
      :position '(279910.0 -169590.0 -530.0000000000582)
      :weapon 'beam))
  :settings (settings)))
