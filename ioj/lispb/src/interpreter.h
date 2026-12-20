#pragma once

namespace lispb {
class Exprs;
struct SemanticAnalyzer;

class Interpreter {
  public:
    Exprs& exprs;
    SemanticAnalyzer& analysis;
};
}
