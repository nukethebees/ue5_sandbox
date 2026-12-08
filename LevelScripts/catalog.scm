(export (rename catalog-data catalog))

(define catalog-data
  (catalog
    :levels '(
      "Batch_benchmark/Batch_benchmark.scm"
      "big_battle/big_battle.scm"
      "defend_capital/defend_capital.scm"
      "DevThreeSecondFailure/DevThreeSecondFailure.scm"
      "FighterSchedulingBenchmark/FighterSchedulingBenchmark.scm")
    :campaigns '("Campaigns/Development.scm")))
