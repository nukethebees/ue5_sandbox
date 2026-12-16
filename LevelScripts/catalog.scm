(import "Libraries/constructors.scm" (catalog make-catalog))
(export catalog)

(define catalog
  (make-catalog
    :levels '(
      "Batch_benchmark/Batch_benchmark.scm"
      "big_battle/big_battle.scm"
      "defend_capital/defend_capital.scm"
      "DevThreeSecondFailure/DevThreeSecondFailure.scm"
      "FighterSchedulingBenchmark/FighterSchedulingBenchmark.scm")
    :campaigns '("Campaigns/Development.scm")))
