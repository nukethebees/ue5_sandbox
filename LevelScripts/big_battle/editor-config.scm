(export scene)
(define scene (level
  :id 'big-battle
  :title "big_battle"
  :description ""
  :player 'bp-testspaceship
  :static-collision (list)
  :entities (list
    (entity
      :id 'blue-hub-generator
      :archetype 'power-node
      :team 'blue
      :position '(965630.0 1559600.0 689220.0))
    (entity
      :id 'bp-testspaceship
      :archetype 'player-fighter
      :team 'white
      :position '(-367910.0 234420.0 1.1641532182693481e-10))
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
      :position '(-2531110.0 3274050.0 3005460.0)
      :rotation '(2.2860618580788737e-14 49.999999999998984 1.0075417770579344e-14))
    (entity
      :id 'capitalship-green-1
      :archetype 'capital-ship
      :team 'green
      :position '(-2516830.0 3299870.0 3005460.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-green-2
      :archetype 'capital-ship
      :team 'green
      :position '(-2516420.0 3329970.0 3005460.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-0
      :archetype 'capital-ship
      :team 'magenta
      :position '(3597570.0 -3397270.0 -2341200.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-1
      :archetype 'capital-ship
      :team 'magenta
      :position '(3563050.0 -3482060.0 -2341200.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-2
      :archetype 'capital-ship
      :team 'magenta
      :position '(3481200.0 -3518020.0 -2341200.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-3
      :archetype 'capital-ship
      :team 'magenta
      :position '(3515720.0 -3433230.0 -2341200.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-4
      :archetype 'capital-ship
      :team 'magenta
      :position '(3481200.0 -3518020.0 -2250810.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-5
      :archetype 'capital-ship
      :team 'magenta
      :position '(3515720.0 -3433230.0 -2250810.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-6
      :archetype 'capital-ship
      :team 'magenta
      :position '(3623250.0 -3528940.0 -2250810.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-magenta-7
      :archetype 'capital-ship
      :team 'magenta
      :position '(3657770.0 -3444150.0 -2250810.0)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-0
      :archetype 'capital-ship
      :team 'red
      :position '(-2743830.0 -4396230.0 1.1641532182693481e-10)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-1
      :archetype 'capital-ship
      :team 'red
      :position '(-2709310.0 -4358130.0 1.1641532182693481e-10)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-2
      :archetype 'capital-ship
      :team 'red
      :position '(-2699570.0 -4439520.0 1.1641532182693481e-10)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-3
      :archetype 'capital-ship
      :team 'red
      :position '(-2665050.0 -4401420.0 1.1641532182693481e-10)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-4
      :archetype 'capital-ship
      :team 'red
      :position '(-2699570.0 -4444940.0 43970.00000000012)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-5
      :archetype 'capital-ship
      :team 'red
      :position '(-2665050.0 -4406840.0 43970.00000000012)
      :rotation '(0.0 50.00000000000006 -0.0))
    (entity
      :id 'capitalship-red-6
      :archetype 'capital-ship
      :team 'red
      :position '(-900640.0 -3561560.0 43969.99999999988)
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
      :position '(-1498270.0 2591380.0 3011270.0))
    (entity
      :id 'fighter-green-1
      :archetype 'fighter
      :team 'green
      :position '(-1498270.0 2591380.0 3029160.0))
    (entity
      :id 'fighter-green-10
      :archetype 'fighter
      :team 'green
      :position '(-1508030.0 2587510.0 3046770.0))
    (entity
      :id 'fighter-green-11
      :archetype 'fighter
      :team 'green
      :position '(-1497600.0 2580640.0 3011270.0))
    (entity
      :id 'fighter-green-12
      :archetype 'fighter
      :team 'green
      :position '(-1518120.0 2582270.0 3046770.0))
    (entity
      :id 'fighter-green-13
      :archetype 'fighter
      :team 'green
      :position '(-1517390.0 2595020.0 3046770.0))
    (entity
      :id 'fighter-green-14
      :archetype 'fighter
      :team 'green
      :position '(-1496550.0 2568960.0 3011270.0))
    (entity
      :id 'fighter-green-15
      :archetype 'fighter
      :team 'green
      :position '(-1508520.0 2575570.0 3011270.0))
    (entity
      :id 'fighter-green-16
      :archetype 'fighter
      :team 'green
      :position '(-1508030.0 2587510.0 3011270.0))
    (entity
      :id 'fighter-green-17
      :archetype 'fighter
      :team 'green
      :position '(-1518120.0 2582270.0 3011270.0))
    (entity
      :id 'fighter-green-18
      :archetype 'fighter
      :team 'green
      :position '(-1517390.0 2595020.0 3011270.0))
    (entity
      :id 'fighter-green-19
      :archetype 'fighter
      :team 'green
      :position '(-1496550.0 2568960.0 3029160.0))
    (entity
      :id 'fighter-green-2
      :archetype 'fighter
      :team 'green
      :position '(-1508520.0 2575570.0 3029160.0))
    (entity
      :id 'fighter-green-20
      :archetype 'fighter
      :team 'green
      :position '(-2562420.0 3188660.0 3029160.0))
    (entity
      :id 'fighter-green-3
      :archetype 'fighter
      :team 'green
      :position '(-1508030.0 2587510.0 3029160.0))
    (entity
      :id 'fighter-green-4
      :archetype 'fighter
      :team 'green
      :position '(-1518120.0 2582270.0 3029160.0))
    (entity
      :id 'fighter-green-5
      :archetype 'fighter
      :team 'green
      :position '(-1517390.0 2595020.0 3029160.0))
    (entity
      :id 'fighter-green-6
      :archetype 'fighter
      :team 'green
      :position '(-2561370.0 3176980.0 3046770.0))
    (entity
      :id 'fighter-green-7
      :archetype 'fighter
      :team 'green
      :position '(-1497600.0 2580640.0 3046770.0))
    (entity
      :id 'fighter-green-8
      :archetype 'fighter
      :team 'green
      :position '(-1498270.0 2591380.0 3046770.0))
    (entity
      :id 'fighter-green-9
      :archetype 'fighter
      :team 'green
      :position '(-1508520.0 2575570.0 3046770.0))
    (entity
      :id 'fighter-red-0
      :archetype 'fighter
      :team 'red
      :position '(-2017050.0 -3231170.0 5810.0))
    (entity
      :id 'fighter-red-1
      :archetype 'fighter
      :team 'red
      :position '(-2017050.0 -3231170.0 23700.0))
    (entity
      :id 'fighter-red-10
      :archetype 'fighter
      :team 'red
      :position '(-2026810.0 -3235040.0 41310.0))
    (entity
      :id 'fighter-red-11
      :archetype 'fighter
      :team 'red
      :position '(-2016380.0 -3241910.0 5810.0))
    (entity
      :id 'fighter-red-12
      :archetype 'fighter
      :team 'red
      :position '(-2036900.0 -3240280.0 41310.0))
    (entity
      :id 'fighter-red-13
      :archetype 'fighter
      :team 'red
      :position '(-2036170.0 -3227530.0 41310.0))
    (entity
      :id 'fighter-red-14
      :archetype 'fighter
      :team 'red
      :position '(-2015330.0 -3253590.0 5810.0))
    (entity
      :id 'fighter-red-15
      :archetype 'fighter
      :team 'red
      :position '(-2027300.0 -3246980.0 5810.0))
    (entity
      :id 'fighter-red-16
      :archetype 'fighter
      :team 'red
      :position '(-2026810.0 -3235040.0 5810.0))
    (entity
      :id 'fighter-red-17
      :archetype 'fighter
      :team 'red
      :position '(-2036900.0 -3240280.0 5810.0))
    (entity
      :id 'fighter-red-18
      :archetype 'fighter
      :team 'red
      :position '(-2036170.0 -3227530.0 5810.0))
    (entity
      :id 'fighter-red-19
      :archetype 'fighter
      :team 'red
      :position '(-2015330.0 -3253590.0 23700.0))
    (entity
      :id 'fighter-red-2
      :archetype 'fighter
      :team 'red
      :position '(-2027300.0 -3246980.0 23700.0))
    (entity
      :id 'fighter-red-20
      :archetype 'fighter
      :team 'red
      :position '(-2016380.0 -3241910.0 23700.0))
    (entity
      :id 'fighter-red-3
      :archetype 'fighter
      :team 'red
      :position '(-2026810.0 -3235040.0 23700.0))
    (entity
      :id 'fighter-red-4
      :archetype 'fighter
      :team 'red
      :position '(-2036900.0 -3240280.0 23700.0))
    (entity
      :id 'fighter-red-5
      :archetype 'fighter
      :team 'red
      :position '(-2036170.0 -3227530.0 23700.0))
    (entity
      :id 'fighter-red-6
      :archetype 'fighter
      :team 'red
      :position '(-2015330.0 -3253590.0 41310.0))
    (entity
      :id 'fighter-red-7
      :archetype 'fighter
      :team 'red
      :position '(-2016380.0 -3241910.0 41310.0))
    (entity
      :id 'fighter-red-8
      :archetype 'fighter
      :team 'red
      :position '(-2017050.0 -3231170.0 41310.0))
    (entity
      :id 'fighter-red-9
      :archetype 'fighter
      :team 'red
      :position '(-2027300.0 -3246980.0 41310.0))
    (entity
      :id 'fighter-yellow-0
      :archetype 'fighter
      :team 'yellow
      :position '(3911180.0 1389540.0 41310.0))
    (entity
      :id 'fighter-yellow-1
      :archetype 'fighter
      :team 'yellow
      :position '(3910450.0 1376790.0 41310.0))
    (entity
      :id 'fighter-yellow-10
      :archetype 'fighter
      :team 'yellow
      :position '(724070.0 -95650.0 23700.0))
    (entity
      :id 'fighter-yellow-100
      :archetype 'fighter
      :team 'yellow
      :position '(3718120.0 2014720.0 41310.0))
    (entity
      :id 'fighter-yellow-101
      :archetype 'fighter
      :team 'yellow
      :position '(3708760.0 2022230.0 23700.0))
    (entity
      :id 'fighter-yellow-102
      :archetype 'fighter
      :team 'yellow
      :position '(3713330.0 2067870.0 23700.0))
    (entity
      :id 'fighter-yellow-103
      :archetype 'fighter
      :team 'yellow
      :position '(3727880.0 2018590.0 23700.0))
    (entity
      :id 'fighter-yellow-104
      :archetype 'fighter
      :team 'yellow
      :position '(3717630.0 2002780.0 5810.0))
    (entity
      :id 'fighter-yellow-105
      :archetype 'fighter
      :team 'yellow
      :position '(3734170.0 2041810.0 41310.0))
    (entity
      :id 'fighter-yellow-106
      :archetype 'fighter
      :team 'yellow
      :position '(3722690.0 2060360.0 23700.0))
    (entity
      :id 'fighter-yellow-107
      :archetype 'fighter
      :team 'yellow
      :position '(3732450.0 2064230.0 23700.0))
    (entity
      :id 'fighter-yellow-108
      :archetype 'fighter
      :team 'yellow
      :position '(4264480.0 1841760.0 41310.0))
    (entity
      :id 'fighter-yellow-109
      :archetype 'fighter
      :team 'yellow
      :position '(4263750.0 1829010.0 41310.0))
    (entity
      :id 'fighter-yellow-11
      :archetype 'fighter
      :team 'yellow
      :position '(3930970.0 1375160.0 23700.0))
    (entity
      :id 'fighter-yellow-110
      :archetype 'fighter
      :team 'yellow
      :position '(4284270.0 1827380.0 23700.0))
    (entity
      :id 'fighter-yellow-111
      :archetype 'fighter
      :team 'yellow
      :position '(4285320.0 1815700.0 23700.0))
    (entity
      :id 'fighter-yellow-112
      :archetype 'fighter
      :team 'yellow
      :position '(4273840.0 1834250.0 5810.0))
    (entity
      :id 'fighter-yellow-113
      :archetype 'fighter
      :team 'yellow
      :position '(4283600.0 1838120.0 5810.0))
    (entity
      :id 'fighter-yellow-114
      :archetype 'fighter
      :team 'yellow
      :position '(4285320.0 1815700.0 5810.0))
    (entity
      :id 'fighter-yellow-115
      :archetype 'fighter
      :team 'yellow
      :position '(4302900.0 1847470.0 41310.0))
    (entity
      :id 'fighter-yellow-116
      :archetype 'fighter
      :team 'yellow
      :position '(4302170.0 1834720.0 41310.0))
    (entity
      :id 'fighter-yellow-117
      :archetype 'fighter
      :team 'yellow
      :position '(4273840.0 1834250.0 41310.0))
    (entity
      :id 'fighter-yellow-118
      :archetype 'fighter
      :team 'yellow
      :position '(4323740.0 1821410.0 41310.0))
    (entity
      :id 'fighter-yellow-119
      :archetype 'fighter
      :team 'yellow
      :position '(4312260.0 1839960.0 23700.0))
    (entity
      :id 'fighter-yellow-12
      :archetype 'fighter
      :team 'yellow
      :position '(3932020.0 1363480.0 23700.0))
    (entity
      :id 'fighter-yellow-120
      :archetype 'fighter
      :team 'yellow
      :position '(4322020.0 1843830.0 23700.0))
    (entity
      :id 'fighter-yellow-121
      :archetype 'fighter
      :team 'yellow
      :position '(4311770.0 1828020.0 23700.0))
    (entity
      :id 'fighter-yellow-122
      :archetype 'fighter
      :team 'yellow
      :position '(4322690.0 1833090.0 23700.0))
    (entity
      :id 'fighter-yellow-123
      :archetype 'fighter
      :team 'yellow
      :position '(4323740.0 1821410.0 23700.0))
    (entity
      :id 'fighter-yellow-124
      :archetype 'fighter
      :team 'yellow
      :position '(4283600.0 1838120.0 41310.0))
    (entity
      :id 'fighter-yellow-125
      :archetype 'fighter
      :team 'yellow
      :position '(4312260.0 1839960.0 5810.0))
    (entity
      :id 'fighter-yellow-126
      :archetype 'fighter
      :team 'yellow
      :position '(4322020.0 1843830.0 5810.0))
    (entity
      :id 'fighter-yellow-127
      :archetype 'fighter
      :team 'yellow
      :position '(4311770.0 1828020.0 5810.0))
    (entity
      :id 'fighter-yellow-128
      :archetype 'fighter
      :team 'yellow
      :position '(4323740.0 1821410.0 5810.0))
    (entity
      :id 'fighter-yellow-129
      :archetype 'fighter
      :team 'yellow
      :position '(4301790.0 1785270.0 41310.0))
    (entity
      :id 'fighter-yellow-13
      :archetype 'fighter
      :team 'yellow
      :position '(3920540.0 1382030.0 5810.0))
    (entity
      :id 'fighter-yellow-130
      :archetype 'fighter
      :team 'yellow
      :position '(4311880.0 1790510.0 41310.0))
    (entity
      :id 'fighter-yellow-131
      :archetype 'fighter
      :team 'yellow
      :position '(4311390.0 1778570.0 41310.0))
    (entity
      :id 'fighter-yellow-132
      :archetype 'fighter
      :team 'yellow
      :position '(4273350.0 1822310.0 41310.0))
    (entity
      :id 'fighter-yellow-133
      :archetype 'fighter
      :team 'yellow
      :position '(4321640.0 1794380.0 23700.0))
    (entity
      :id 'fighter-yellow-134
      :archetype 'fighter
      :team 'yellow
      :position '(4311880.0 1790510.0 5810.0))
    (entity
      :id 'fighter-yellow-135
      :archetype 'fighter
      :team 'yellow
      :position '(4311390.0 1778570.0 5810.0))
    (entity
      :id 'fighter-yellow-136
      :archetype 'fighter
      :team 'yellow
      :position '(4284270.0 1827380.0 41310.0))
    (entity
      :id 'fighter-yellow-137
      :archetype 'fighter
      :team 'yellow
      :position '(4323360.0 1771960.0 5810.0))
    (entity
      :id 'fighter-yellow-138
      :archetype 'fighter
      :team 'yellow
      :position '(4259910.0 1796120.0 41310.0))
    (entity
      :id 'fighter-yellow-139
      :archetype 'fighter
      :team 'yellow
      :position '(4259180.0 1783370.0 41310.0))
    (entity
      :id 'fighter-yellow-14
      :archetype 'fighter
      :team 'yellow
      :position '(3930300.0 1385900.0 5810.0))
    (entity
      :id 'fighter-yellow-140
      :archetype 'fighter
      :team 'yellow
      :position '(4269270.0 1788610.0 41310.0))
    (entity
      :id 'fighter-yellow-141
      :archetype 'fighter
      :team 'yellow
      :position '(4259910.0 1796120.0 23700.0))
    (entity
      :id 'fighter-yellow-142
      :archetype 'fighter
      :team 'yellow
      :position '(4264480.0 1841760.0 23700.0))
    (entity
      :id 'fighter-yellow-143
      :archetype 'fighter
      :team 'yellow
      :position '(4279030.0 1792480.0 23700.0))
    (entity
      :id 'fighter-yellow-144
      :archetype 'fighter
      :team 'yellow
      :position '(4268780.0 1776670.0 5810.0))
    (entity
      :id 'fighter-yellow-145
      :archetype 'fighter
      :team 'yellow
      :position '(4285320.0 1815700.0 41310.0))
    (entity
      :id 'fighter-yellow-146
      :archetype 'fighter
      :team 'yellow
      :position '(4273840.0 1834250.0 23700.0))
    (entity
      :id 'fighter-yellow-147
      :archetype 'fighter
      :team 'yellow
      :position '(4283600.0 1838120.0 23700.0))
    (entity
      :id 'fighter-yellow-15
      :archetype 'fighter
      :team 'yellow
      :position '(724070.0 -95650.0 5810.0))
    (entity
      :id 'fighter-yellow-16
      :archetype 'fighter
      :team 'yellow
      :position '(3932020.0 1363480.0 5810.0))
    (entity
      :id 'fighter-yellow-17
      :archetype 'fighter
      :team 'yellow
      :position '(3949600.0 1395250.0 41310.0))
    (entity
      :id 'fighter-yellow-18
      :archetype 'fighter
      :team 'yellow
      :position '(3948870.0 1382500.0 41310.0))
    (entity
      :id 'fighter-yellow-19
      :archetype 'fighter
      :team 'yellow
      :position '(762980.0 -78000.0 41310.0))
    (entity
      :id 'fighter-yellow-2
      :archetype 'fighter
      :team 'yellow
      :position '(3920540.0 1382030.0 41310.0))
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
      :position '(3970440.0 1369190.0 41310.0))
    (entity
      :id 'fighter-yellow-25
      :archetype 'fighter
      :team 'yellow
      :position '(3958960.0 1387740.0 23700.0))
    (entity
      :id 'fighter-yellow-26
      :archetype 'fighter
      :team 'yellow
      :position '(3968720.0 1391610.0 23700.0))
    (entity
      :id 'fighter-yellow-27
      :archetype 'fighter
      :team 'yellow
      :position '(3958470.0 1375800.0 23700.0))
    (entity
      :id 'fighter-yellow-28
      :archetype 'fighter
      :team 'yellow
      :position '(3969390.0 1380870.0 23700.0))
    (entity
      :id 'fighter-yellow-29
      :archetype 'fighter
      :team 'yellow
      :position '(3970440.0 1369190.0 23700.0))
    (entity
      :id 'fighter-yellow-3
      :archetype 'fighter
      :team 'yellow
      :position '(3930300.0 1385900.0 41310.0))
    (entity
      :id 'fighter-yellow-30
      :archetype 'fighter
      :team 'yellow
      :position '(3958960.0 1387740.0 5810.0))
    (entity
      :id 'fighter-yellow-31
      :archetype 'fighter
      :team 'yellow
      :position '(3968720.0 1391610.0 5810.0))
    (entity
      :id 'fighter-yellow-32
      :archetype 'fighter
      :team 'yellow
      :position '(3958470.0 1375800.0 5810.0))
    (entity
      :id 'fighter-yellow-33
      :archetype 'fighter
      :team 'yellow
      :position '(3970440.0 1369190.0 5810.0))
    (entity
      :id 'fighter-yellow-34
      :archetype 'fighter
      :team 'yellow
      :position '(753240.0 -119940.0 41310.0))
    (entity
      :id 'fighter-yellow-35
      :archetype 'fighter
      :team 'yellow
      :position '(3948490.0 1333050.0 41310.0))
    (entity
      :id 'fighter-yellow-36
      :archetype 'fighter
      :team 'yellow
      :position '(3958580.0 1338290.0 41310.0))
    (entity
      :id 'fighter-yellow-37
      :archetype 'fighter
      :team 'yellow
      :position '(772360.0 -123580.0 41310.0))
    (entity
      :id 'fighter-yellow-38
      :archetype 'fighter
      :team 'yellow
      :position '(3958090.0 1326350.0 41310.0))
    (entity
      :id 'fighter-yellow-39
      :archetype 'fighter
      :team 'yellow
      :position '(773030.0 -134320.0 41310.0))
    (entity
      :id 'fighter-yellow-4
      :archetype 'fighter
      :team 'yellow
      :position '(3920050.0 1370090.0 41310.0))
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
      :position '(3968340.0 1342160.0 23700.0))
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
      :position '(3958580.0 1338290.0 5810.0))
    (entity
      :id 'fighter-yellow-48
      :archetype 'fighter
      :team 'yellow
      :position '(772360.0 -123580.0 5810.0))
    (entity
      :id 'fighter-yellow-49
      :archetype 'fighter
      :team 'yellow
      :position '(3958090.0 1326350.0 5810.0))
    (entity
      :id 'fighter-yellow-5
      :archetype 'fighter
      :team 'yellow
      :position '(3930970.0 1375160.0 41310.0))
    (entity
      :id 'fighter-yellow-50
      :archetype 'fighter
      :team 'yellow
      :position '(3970060.0 1319740.0 5810.0))
    (entity
      :id 'fighter-yellow-51
      :archetype 'fighter
      :team 'yellow
      :position '(3906610.0 1343900.0 41310.0))
    (entity
      :id 'fighter-yellow-52
      :archetype 'fighter
      :team 'yellow
      :position '(3905880.0 1331150.0 41310.0))
    (entity
      :id 'fighter-yellow-53
      :archetype 'fighter
      :team 'yellow
      :position '(3915970.0 1336390.0 41310.0))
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
      :position '(3906610.0 1343900.0 23700.0))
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
      :position '(3911180.0 1389540.0 23700.0))
    (entity
      :id 'fighter-yellow-60
      :archetype 'fighter
      :team 'yellow
      :position '(3925730.0 1340260.0 23700.0))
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
      :position '(3915480.0 1324450.0 5810.0))
    (entity
      :id 'fighter-yellow-67
      :archetype 'fighter
      :team 'yellow
      :position '(731470.0 -147900.0 5810.0))
    (entity
      :id 'fighter-yellow-68
      :archetype 'fighter
      :team 'yellow
      :position '(3713330.0 2067870.0 41310.0))
    (entity
      :id 'fighter-yellow-69
      :archetype 'fighter
      :team 'yellow
      :position '(3712600.0 2055120.0 41310.0))
    (entity
      :id 'fighter-yellow-7
      :archetype 'fighter
      :team 'yellow
      :position '(3932020.0 1363480.0 41310.0))
    (entity
      :id 'fighter-yellow-70
      :archetype 'fighter
      :team 'yellow
      :position '(3733120.0 2053490.0 23700.0))
    (entity
      :id 'fighter-yellow-71
      :archetype 'fighter
      :team 'yellow
      :position '(3734170.0 2041810.0 23700.0))
    (entity
      :id 'fighter-yellow-72
      :archetype 'fighter
      :team 'yellow
      :position '(3722690.0 2060360.0 5810.0))
    (entity
      :id 'fighter-yellow-73
      :archetype 'fighter
      :team 'yellow
      :position '(3732450.0 2064230.0 5810.0))
    (entity
      :id 'fighter-yellow-74
      :archetype 'fighter
      :team 'yellow
      :position '(3734170.0 2041810.0 5810.0))
    (entity
      :id 'fighter-yellow-75
      :archetype 'fighter
      :team 'yellow
      :position '(3751750.0 2073580.0 41310.0))
    (entity
      :id 'fighter-yellow-76
      :archetype 'fighter
      :team 'yellow
      :position '(3751020.0 2060830.0 41310.0))
    (entity
      :id 'fighter-yellow-77
      :archetype 'fighter
      :team 'yellow
      :position '(3722690.0 2060360.0 41310.0))
    (entity
      :id 'fighter-yellow-78
      :archetype 'fighter
      :team 'yellow
      :position '(3772590.0 2047520.0 41310.0))
    (entity
      :id 'fighter-yellow-79
      :archetype 'fighter
      :team 'yellow
      :position '(3761110.0 2066070.0 23700.0))
    (entity
      :id 'fighter-yellow-8
      :archetype 'fighter
      :team 'yellow
      :position '(3920540.0 1382030.0 23700.0))
    (entity
      :id 'fighter-yellow-80
      :archetype 'fighter
      :team 'yellow
      :position '(3770870.0 2069940.0 23700.0))
    (entity
      :id 'fighter-yellow-81
      :archetype 'fighter
      :team 'yellow
      :position '(3760620.0 2054130.0 23700.0))
    (entity
      :id 'fighter-yellow-82
      :archetype 'fighter
      :team 'yellow
      :position '(3771540.0 2059200.0 23700.0))
    (entity
      :id 'fighter-yellow-83
      :archetype 'fighter
      :team 'yellow
      :position '(3772590.0 2047520.0 23700.0))
    (entity
      :id 'fighter-yellow-84
      :archetype 'fighter
      :team 'yellow
      :position '(3732450.0 2064230.0 41310.0))
    (entity
      :id 'fighter-yellow-85
      :archetype 'fighter
      :team 'yellow
      :position '(3761110.0 2066070.0 5810.0))
    (entity
      :id 'fighter-yellow-86
      :archetype 'fighter
      :team 'yellow
      :position '(3770870.0 2069940.0 5810.0))
    (entity
      :id 'fighter-yellow-87
      :archetype 'fighter
      :team 'yellow
      :position '(3760620.0 2054130.0 5810.0))
    (entity
      :id 'fighter-yellow-88
      :archetype 'fighter
      :team 'yellow
      :position '(3772590.0 2047520.0 5810.0))
    (entity
      :id 'fighter-yellow-89
      :archetype 'fighter
      :team 'yellow
      :position '(3750640.0 2011380.0 41310.0))
    (entity
      :id 'fighter-yellow-9
      :archetype 'fighter
      :team 'yellow
      :position '(3930300.0 1385900.0 23700.0))
    (entity
      :id 'fighter-yellow-90
      :archetype 'fighter
      :team 'yellow
      :position '(3760730.0 2016620.0 41310.0))
    (entity
      :id 'fighter-yellow-91
      :archetype 'fighter
      :team 'yellow
      :position '(3760240.0 2004680.0 41310.0))
    (entity
      :id 'fighter-yellow-92
      :archetype 'fighter
      :team 'yellow
      :position '(3722200.0 2048420.0 41310.0))
    (entity
      :id 'fighter-yellow-93
      :archetype 'fighter
      :team 'yellow
      :position '(3770490.0 2020490.0 23700.0))
    (entity
      :id 'fighter-yellow-94
      :archetype 'fighter
      :team 'yellow
      :position '(3760730.0 2016620.0 5810.0))
    (entity
      :id 'fighter-yellow-95
      :archetype 'fighter
      :team 'yellow
      :position '(3760240.0 2004680.0 5810.0))
    (entity
      :id 'fighter-yellow-96
      :archetype 'fighter
      :team 'yellow
      :position '(3733120.0 2053490.0 41310.0))
    (entity
      :id 'fighter-yellow-97
      :archetype 'fighter
      :team 'yellow
      :position '(3772210.0 1998070.0 5810.0))
    (entity
      :id 'fighter-yellow-98
      :archetype 'fighter
      :team 'yellow
      :position '(3708760.0 2022230.0 41310.0))
    (entity
      :id 'fighter-yellow-99
      :archetype 'fighter
      :team 'yellow
      :position '(3708030.0 2009480.0 41310.0))
    (entity
      :id 'green-honey-relay
      :archetype 'power-node
      :team 'green
      :position '(-2782720.0 3476630.0 3065460.0)
      :power-node-mode 'relay)
    (entity
      :id 'green-hub-generator
      :archetype 'power-node
      :team 'green
      :position '(-2922560.0 4116990.0 3065460.0))
    (entity
      :id 'green-pollen-relay
      :archetype 'power-node
      :team 'green
      :position '(-2882560.0 4098990.0 3065460.0)
      :power-node-mode 'relay)
    (entity
      :id 'green-royal-jelly-relay
      :archetype 'power-node
      :team 'green
      :position '(-3578790.0 3454630.0 3075460.0)
      :power-node-mode 'relay)
    (entity
      :id 'green-satellite-generator
      :archetype 'power-node
      :team 'green
      :position '(-3618790.0 3472630.0 3075460.0))
    (entity
      :id 'green-wax-relay
      :archetype 'power-node
      :team 'green
      :position '(-3658790.0 3454630.0 3075460.0)
      :power-node-mode 'relay)
    (entity
      :id 'orange-honey-relay
      :archetype 'power-node
      :team 'magenta
      :position '(2691910.0 -3654240.0 -2265490.0)
      :power-node-mode 'relay)
    (entity
      :id 'orange-hub-generator
      :archetype 'power-node
      :team 'magenta
      :position '(3621990.0 -3577600.0 -2265490.0))
    (entity
      :id 'orange-pollen-relay
      :archetype 'power-node
      :team 'magenta
      :position '(3778210.0 -2335750.0 -2249520.0)
      :power-node-mode 'relay)
    (entity
      :id 'orange-royal-jelly-relay
      :archetype 'power-node
      :team 'magenta
      :position '(3651990.0 -3975600.0 -2215490.0)
      :power-node-mode 'relay)
    (entity
      :id 'orange-satellite-generator
      :archetype 'power-node
      :team 'magenta
      :position '(3611990.0 -3957600.0 -2215490.0))
    (entity
      :id 'orange-wax-relay
      :archetype 'power-node
      :team 'magenta
      :position '(2681910.0 -4034240.0 -2215490.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-generator-red-0
      :archetype 'power-node
      :team 'red
      :position '(-2854310.0 -4289010.0 1840.0000000000437))
    (entity
      :id 'power-generator-red-1
      :archetype 'power-node
      :team 'red
      :position '(-3722330.0 -4282970.0 70000.0))
    (entity
      :id 'power-generator-red-2
      :archetype 'power-node
      :team 'red
      :position '(-3157060.0 -3652680.0 70000.0))
    (entity
      :id 'power-relay-blue-0
      :archetype 'power-node
      :team 'blue
      :position '(1087330.0 1865550.0 729220.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-blue-1
      :archetype 'power-node
      :team 'blue
      :position '(1127200.0 1841230.0 729220.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-blue-2
      :archetype 'power-node
      :team 'blue
      :position '(1106330.0 1659780.0 729220.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-blue-3
      :archetype 'power-node
      :team 'blue
      :position '(1167330.0 1865550.0 729220.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-blue-4
      :archetype 'power-node
      :team 'blue
      :position '(1123440.0 1754560.0 729220.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-blue-5
      :archetype 'power-node
      :team 'blue
      :position '(1147330.0 1495550.0 689220.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-blue-6
      :archetype 'power-node
      :team 'blue
      :position '(1067330.0 1495550.0 689220.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-0
      :archetype 'power-node
      :team 'red
      :position '(-2852190.0 -4471760.0 2910.0000000001164)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-1
      :archetype 'power-node
      :team 'red
      :position '(-2774590.0 -4479750.0 2910.0000000001164)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-10
      :archetype 'power-node
      :team 'red
      :position '(-3682330.0 -4300970.0 70000.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-2
      :archetype 'power-node
      :team 'red
      :position '(-2829750.0 -4546700.0 2910.0000000001164)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-3
      :archetype 'power-node
      :team 'red
      :position '(-2730460.0 -4558490.0 2910.0000000001164)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-4
      :archetype 'power-node
      :team 'red
      :position '(-2757540.0 -4307710.0 2910.0000000001164)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-5
      :archetype 'power-node
      :team 'red
      :position '(-3762330.0 -4300970.0 70000.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-6
      :archetype 'power-node
      :team 'red
      :position '(-3197060.0 -3670680.0 70000.0)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-7
      :archetype 'power-node
      :team 'red
      :position '(-2820620.0 -4591970.0 60000.00000000012)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-8
      :archetype 'power-node
      :team 'red
      :position '(-2740620.0 -4591970.0 60000.00000000012)
      :power-node-mode 'relay)
    (entity
      :id 'power-relay-red-9
      :archetype 'power-node
      :team 'red
      :position '(-3117060.0 -3670680.0 70000.0)
      :power-node-mode 'relay)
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
      :id 'repaircraft-orange-0
      :archetype 'repair-craft
      :team 'magenta
      :position '(3682790.0 -2179060.0 -2289070.0))
    (entity
      :id 'repaircraft-orange-1
      :archetype 'repair-craft
      :team 'magenta
      :position '(3639300.0 -2282340.0 -2289070.0))
    (entity
      :id 'repaircraft-orange-2
      :archetype 'repair-craft
      :team 'magenta
      :position '(3806740.0 -2277540.0 -2289070.0))
    (entity
      :id 'repaircraft-orange-3
      :archetype 'repair-craft
      :team 'magenta
      :position '(3706760.0 -2179010.0 -2289070.0))
    (entity
      :id 'transport-red-0
      :archetype 'transport
      :team 'red
      :position '(-1788560.0 -3504680.0 64500.0))
    (entity
      :id 'transport-red-1
      :archetype 'transport
      :team 'red
      :position '(-1708560.0 -3504680.0 64500.0))
    (entity
      :id 'transport-red-2
      :archetype 'transport
      :team 'red
      :position '(-2141060.0 -3004680.0 180000.0))
    (entity
      :id 'transport-red-3
      :archetype 'transport
      :team 'red
      :position '(-3208560.0 -3734680.0 74500.0))
    (entity
      :id 'turret-beam-red-0
      :archetype 'static-turret
      :team 'red
      :position '(-1628320.0 -3129940.0 -530.0000000000728)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-1
      :archetype 'static-turret
      :team 'red
      :position '(-2663470.0 -4298630.0 -529.9999999999272)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-10
      :archetype 'static-turret
      :team 'red
      :position '(-2642590.0 -4286110.0 -529.9999999999418)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-11
      :archetype 'static-turret
      :team 'red
      :position '(-2640710.0 -4301560.0 12950.000000000058)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-12
      :archetype 'static-turret
      :team 'red
      :position '(-1599030.0 -3134820.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-13
      :archetype 'static-turret
      :team 'red
      :position '(-1613610.0 -3142490.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-14
      :archetype 'static-turret
      :team 'red
      :position '(-1609480.0 -3136000.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-15
      :archetype 'static-turret
      :team 'red
      :position '(-1619910.0 -3147340.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-16
      :archetype 'static-turret
      :team 'red
      :position '(-2662190.0 -4285530.0 12950.000000000058)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-17
      :archetype 'static-turret
      :team 'red
      :position '(-2666970.0 -4292150.0 12950.000000000058)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-18
      :archetype 'static-turret
      :team 'red
      :position '(-1615740.0 -3127690.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-19
      :archetype 'static-turret
      :team 'red
      :position '(-2667870.0 -4275710.0 12950.000000000058)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-2
      :archetype 'static-turret
      :team 'red
      :position '(-2666970.0 -4292150.0 -529.9999999999345)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-20
      :archetype 'static-turret
      :team 'red
      :position '(-1628320.0 -3129940.0 12949.999999999942)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-21
      :archetype 'static-turret
      :team 'red
      :position '(-2673790.0 -4274010.0 12950.000000000058)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-22
      :archetype 'static-turret
      :team 'red
      :position '(-2640710.0 -4301560.0 30040.00000000006)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-23
      :archetype 'static-turret
      :team 'red
      :position '(-2642590.0 -4286110.0 30040.00000000006)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-24
      :archetype 'static-turret
      :team 'red
      :position '(-2657170.0 -4293780.0 30040.00000000006)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-25
      :archetype 'static-turret
      :team 'red
      :position '(-1609480.0 -3136000.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-26
      :archetype 'static-turret
      :team 'red
      :position '(-1619910.0 -3147340.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-27
      :archetype 'static-turret
      :team 'red
      :position '(-2662190.0 -4285530.0 30040.00000000006)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-28
      :archetype 'static-turret
      :team 'red
      :position '(-2666970.0 -4292150.0 30040.00000000006)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-29
      :archetype 'static-turret
      :team 'red
      :position '(-1615740.0 -3127690.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-3
      :archetype 'static-turret
      :team 'red
      :position '(-2673790.0 -4274010.0 -529.9999999999491)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-30
      :archetype 'static-turret
      :team 'red
      :position '(-1624310.0 -3124420.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-31
      :archetype 'static-turret
      :team 'red
      :position '(-1628320.0 -3129940.0 30039.99999999994)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-32
      :archetype 'static-turret
      :team 'red
      :position '(-2673790.0 -4274010.0 30040.00000000006)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-4
      :archetype 'static-turret
      :team 'red
      :position '(-1624310.0 -3124420.0 -530.0000000000437)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-5
      :archetype 'static-turret
      :team 'red
      :position '(-2662190.0 -4285530.0 -529.9999999999418)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-6
      :archetype 'static-turret
      :team 'red
      :position '(-1613610.0 -3142490.0 -530.0000000000655)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-7
      :archetype 'static-turret
      :team 'red
      :position '(-1609480.0 -3136000.0 -530.0000000000582)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-8
      :archetype 'static-turret
      :team 'red
      :position '(-1615740.0 -3127690.0 -530.0000000000582)
      :weapon 'beam)
    (entity
      :id 'turret-beam-red-9
      :archetype 'static-turret
      :team 'red
      :position '(-2640710.0 -4301560.0 -529.9999999999418)
      :weapon 'beam))
  :settings (settings)))
