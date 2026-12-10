#pragma once

#include <ioj/presentation/spark_queue.h>

namespace ioj {
class USparkRendererComponent;
} // namespace ioj

class SPACEGAMERENDERING_API FSparkEffects {
  public:
    explicit FSparkEffects(ioj::USparkRendererComponent& renderer);

    void queue_burst(ioj::presentation::SparkBurst const& burst);
    void commit(float dt);
  private:
    ioj::USparkRendererComponent* renderer_;
    ioj::presentation::SparkQueue queue_;
};
