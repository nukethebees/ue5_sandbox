#pragma once

#include <ioj/presentation/spark_burst.h>
#include <ioj/settings/spark_settings.h>

#include <cstdint>

namespace ioj::presentation {
auto normalize_spark_renderer_settings(SparkRendererSettings settings) -> SparkRendererSettings;
auto spark_particle_count(SparkBurst const& burst) -> std::int32_t;
}
