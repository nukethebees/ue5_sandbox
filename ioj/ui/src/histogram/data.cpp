#include "ioj/ui/histogram.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace ioj::ui::histogram {
void Data::set_samples(std::vector<float> samples) {
    samples_ = std::move(samples);
    rebuild_bins();
}

void Data::clear_samples() {
    samples_.clear();
    rebuild_bins();
}

auto Data::set_configuration(float const domain_minimum,
                             float const domain_maximum,
                             std::int32_t const bin_count) -> bool {
    if (!is_valid_configuration(domain_minimum, domain_maximum, bin_count)) {
        return false;
    }
    domain_minimum_ = domain_minimum;
    domain_maximum_ = domain_maximum;
    bin_count_ = bin_count;
    rebuild_bins();
    return true;
}

void Data::rebuild_bins() {
    bins_ = build_bins(samples_, domain_minimum_, domain_maximum_, bin_count_);
}
}
