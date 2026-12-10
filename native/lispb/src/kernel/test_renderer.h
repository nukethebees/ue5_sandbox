#pragma once

#include "lowering.h"
#include "reference_evaluator.h"

#include <lispb/cpp/indices.h>
#include <lispb/kernel/indices.h>

#include <span>

namespace lispb::cpp {
class CppIR;
}

namespace lispb::kernel {

auto lower_standard_tests(lispb::cpp::CppIR& cpp,
                          EmissionId const emission,
                          ModuleId const module,
                          Document const& document,
                          std::span<ReferenceFixture const> fixtures) -> lispb::cpp::CppFileId;

}
