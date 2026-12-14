#pragma once

#include <lispb/indices.h>
#include <material_gen/Diagnostic.h>
#include <material_gen/MaterialSettings.h>
#include <material_gen/Nodes.h>
#include <material_gen/OutputNodes.h>
#include <material_gen/Parameters.h>

#include <expected>
#include <utility>
#include <vector>
namespace lispb {
class Strings;
}

namespace material_synth {

struct MaterialIR {
    MaterialSettings settings;
    Parameters parameters;
    Nodes nodes;
    OutputNodes outputs;
    std::vector<lispb::StringId> texture_dependencies;
};

class ValidatedMaterial {
  public:
    static auto try_make(MaterialIR material, lispb::Strings const& strings)
        -> std::expected<ValidatedMaterial, Diagnostic>;
    auto get() const -> MaterialIR const& { return material_; }

  private:
    explicit ValidatedMaterial(MaterialIR material)
        : material_{std::move(material)} {}

    MaterialIR material_;
};

}
