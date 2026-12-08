#pragma once

#include <ioj/presentation/spark_burst_emission.h>
#include <ioj/settings/spark_settings.h>

namespace ioj::presentation {
struct SparkBurst {
    SparkBurstEmission emission;
    SparkBurstStyle style;
};
}
