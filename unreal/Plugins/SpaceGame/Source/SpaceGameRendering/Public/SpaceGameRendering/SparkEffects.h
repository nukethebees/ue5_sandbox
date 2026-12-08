#pragma once

#include <ioj/presentation/spark_particle_record.h>
#include <ioj/presentation/spark_queue.h>

#include <memory_resource>
#include <vector>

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
    std::pmr::vector<ioj::presentation::SparkParticleRecord> expanded_particles_;
};
