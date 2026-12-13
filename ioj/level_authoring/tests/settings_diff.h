#pragma once

#include <ioj/frequency.h>
#include <ioj/testing/math_diff.h>

namespace ioj {
inline void diff_members(Frequency const expected, Frequency const actual, DiffContext& context) {
    context.diff("hz", expected.hz(), actual.hz());
}
}
