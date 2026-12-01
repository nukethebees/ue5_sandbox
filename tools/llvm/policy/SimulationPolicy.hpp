#pragma once

#include <llvm/ADT/DenseMap.h>

namespace clang {
class CXXRecordDecl;
class Expr;
class Stmt;
}

namespace clang::ioj {
class PolicyContext;

enum class LoopRegion { non_repeating, repeating };

class SimulationPolicy {
    enum class ViewKind { ordinary, view };

  public:
    explicit SimulationPolicy(PolicyContext& context);
    void check(Stmt const& statement, LoopRegion region);
    static LoopRegion child_region(Stmt const* parent, Stmt const& child, LoopRegion parent_region);

  private:
    void check_view(Expr const& expression);
    bool named_view(CXXRecordDecl const& declaration);
    bool is_view_record(CXXRecordDecl const* record);

    PolicyContext& context_;
    llvm::DenseMap<CXXRecordDecl const*, ViewKind> named_views_;
    llvm::DenseMap<CXXRecordDecl const*, ViewKind> view_records_;
};
}
