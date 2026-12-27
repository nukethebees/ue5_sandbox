#pragma once

#include "PolicyRestrictions.hpp"

#include <clang/AST/Type.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/ArrayRef.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/SmallVector.h>

namespace clang {
class Decl;
class Expr;
class Stmt;
class TemplateArgument;
class VarDecl;
}

namespace clang::ioj {

class PolicyContext;

class RestrictedTypes {
    using VisitedTypes = llvm::SmallPtrSetImpl<Type const*>;

    enum class ValueUse { discarded, consumed };
    enum class Provenance { unproven, external };

    struct Frame {
        Stmt const* statement{};
        RestrictionMask owned{};
        RestrictionMask deferred{};
        RestrictionMask return_type{};
        ValueUse use{ValueUse::discarded};
    };

    struct Read {
        VarDecl const* storage;
        SourceLocation location;
        RestrictionMask mask;
    };

    struct Loop {
        explicit Loop(Stmt const& loop)
            : statement{&loop} {}

        Stmt const* statement;
        Stmt const* initializer{};
        llvm::SmallPtrSet<VarDecl const*, 4> iteration_locals;
        llvm::SmallVector<Read, 4> reads;
    };

  public:
    explicit RestrictedTypes(PolicyContext& policy);
    void enter(Decl const& declaration);
    void enter(Stmt const& statement);
    void leave();

  private:
    RestrictionMask classify(QualType type);
    RestrictionMask inspect(QualType type, VisitedTypes& visited);
    RestrictionMask inspect_argument(TemplateArgument const& argument, VisitedTypes& visited);
    static ValueUse child_use(Stmt const* parent, Stmt const& child, ValueUse parent_use);
    RestrictionMask expression_mask(Expr const& expression, ValueUse use);
    Provenance value_provenance(Expr const* expression);
    Provenance local_provenance(VarDecl const& variable);
    void invalidate(Expr const* target);
    void finish_call_or_assignment(Stmt const& statement);
    void defer_loop_reads(Expr const& expression,
                          RestrictionMask mask,
                          llvm::ArrayRef<VarDecl const*> dependencies);
    void diagnose(SourceLocation location, RestrictionMask mask);

    PolicyContext& policy_;
    llvm::SmallVector<Frame, 32> frames_;
    llvm::SmallVector<Loop, 2> loops_;
    llvm::SmallVectorImpl<VarDecl const*>* read_dependencies_{};
    llvm::DenseMap<Type const*, RestrictionMask> classifications_;
    llvm::DenseMap<VarDecl const*, Provenance> snapshots_;
    llvm::SmallPtrSet<VarDecl const*, 8> resolving_;
    llvm::DenseSet<VarDecl const*> invalidated_;
};

} // namespace clang::ioj
