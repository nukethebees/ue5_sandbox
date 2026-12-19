#pragma once

#include <lispb/text_artifact.h>

#include <vector>

namespace lispb {

struct Compilation {
    std::vector<TextArtifact> artifacts;
};

}
