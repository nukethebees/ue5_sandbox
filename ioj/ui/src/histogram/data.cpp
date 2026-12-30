#include "ioj/ui/histogram.h"
#include <ioj/require.h>

#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace ioj::ui::histogram {
void Data::set_samples(std::span<float const> samples) {
    require(std::in_range<std::uint32_t>(samples.size()), "Too many histogram samples");
    auto const count{static_cast<std::uint32_t>(samples.size())};
    if (count > samples_.num()) {
        samples_.set_num_uninitialised(count);
    }
    // The source may be a slice of the previous samples.
    if (count != 0) {
        std::memmove(samples_.data(), samples.data(), samples.size_bytes());
    }
    samples_.set_num_uninitialised(count);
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
    build_bins(samples_, domain_minimum_, domain_maximum_, bin_count_, bins_);
}
}
