#include "SimulationPolicy.hpp"

#include "PolicyContext.hpp"

#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/ExprConcepts.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/Type.h>
#include <clang/Basic/DiagnosticFrontend.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringSwitch.h>

namespace clang::ioj {

SimulationPolicy::SimulationPolicy(PolicyContext& context)
    : context_{context} {}

bool SimulationPolicy::named_view(CXXRecordDecl const& declaration) {
    auto const* key{declaration.getCanonicalDecl()};
    if (auto const found{named_views_.find(key)}; found != named_views_.end()) {
        return found->second == ViewKind::view;
    }
    bool const recognized{
        llvm::StringSwitch<bool>(declaration.getQualifiedNameAsString())
            .Cases({"std::span", "ioj::Vector3SoAView"}, true)
            .Cases({"ioj::TickCountdownView", "ioj::PeriodicTickCountdownView"}, true)
            .Cases({"ioj::soa_storage_detail::CompactViewState",
                    "ioj::soa_storage_detail::VectorView"},
                   true)
            .Cases({"ioj::sim::HealthView", "ioj::sim::HealthConstView"}, true)
            .Cases({"ioj::sim::DirectDamageEventsView", "ioj::sim::DirectDamageEventsConstView"},
                   true)
            .Cases({"ioj::sim::EntityDeathInfoView", "ioj::sim::EntityDeathInfoConstView"}, true)
            .Cases(
                {"ioj::sim::EntityEntityOverlapsView", "ioj::sim::EntityEntityOverlapsConstView"},
                true)
            .Cases(
                {"ioj::sim::EntityStaticOverlapsView", "ioj::sim::EntityStaticOverlapsConstView"},
                true)
            .Cases({"ioj::sim::LineTracesView", "ioj::sim::LineTracesConstView"}, true)
            .Cases({"ioj::Rotators3fView", "ioj::Rotators3fConstView"}, true)
            .Cases({"ioj::sim::TraceHitsView", "ioj::sim::TraceHitsConstView"}, true)
            .Cases({"ioj::sim::LevelSpawnGroupsView", "ioj::sim::LevelSpawnGroupsConstView"}, true)
            .Cases({"ioj::sim::PlayerAgentView", "ioj::sim::AgentTargetView"}, true)
            .Case("ioj::sim::collision::DetectedOverlapsView", true)
            .Default(false)};
    named_views_.try_emplace(key, recognized ? ViewKind::view : ViewKind::ordinary);
    return recognized;
}

bool SimulationPolicy::is_view_record(CXXRecordDecl const* record) {
    if (!record) {
        return false;
    }
    auto const* key{record->getCanonicalDecl()};
    if (auto const found{view_records_.find(key)}; found != view_records_.end()) {
        return found->second == ViewKind::view;
    }

    auto const* specialization{dyn_cast<ClassTemplateSpecializationDecl>(record)};
    auto const* declaration{
        specialization ? specialization->getSpecializedTemplate()->getTemplatedDecl() : record};
    bool view{named_view(*declaration)};
    if (auto const* definition{record->getDefinition()}; !view && definition) {
        for (auto const& base : definition->bases()) {
            if (is_view_record(base.getType()->getAsCXXRecordDecl())) {
                view = true;
                break;
            }
        }
    }
    view_records_.try_emplace(key, view ? ViewKind::view : ViewKind::ordinary);
    return view;
}

LoopRegion SimulationPolicy::child_region(Stmt const* parent,
                                          Stmt const& child,
                                          LoopRegion parent_region) {
    if (!parent) {
        return parent_region;
    }
    if (isa<UnaryExprOrTypeTraitExpr, CXXNoexceptExpr, RequiresExpr>(parent)) {
        return LoopRegion::non_repeating;
    }
    if (auto const* lambda{dyn_cast<LambdaExpr>(parent)}; lambda && &child == lambda->getBody()) {
        return LoopRegion::non_repeating;
    }
    if (parent_region == LoopRegion::repeating || isa<WhileStmt, DoStmt>(parent)) {
        return LoopRegion::repeating;
    }
    if (auto const* loop{dyn_cast<ForStmt>(parent)}) {
        if (&child == loop->getBody() || &child == loop->getCond() || &child == loop->getInc() ||
            &child == loop->getConditionVariableDeclStmt()) {
            return LoopRegion::repeating;
        }
    }
    if (auto const* loop{dyn_cast<CXXForRangeStmt>(parent)}) {
        if (&child == loop->getBody() || &child == loop->getLoopVarStmt()) {
            return LoopRegion::repeating;
        }
    }
    return LoopRegion::non_repeating;
}

// The condition rule counts explicit calls (including operator()), but skips
// implicit conversions and overloaded operator syntax while inspecting operands.
static bool condition_calls(Stmt const* statement) {
    if (!statement) {
        return false;
    }
    if (auto const* expression{dyn_cast<Expr>(statement)}) {
        statement = expression->IgnoreUnlessSpelledInSource();
    }
    if (auto const* call{dyn_cast<CallExpr>(statement)}) {
        auto const* op{dyn_cast<CXXOperatorCallExpr>(call)};
        if (!op || op->getOperator() == OO_Call) {
            return true;
        }
    }
    return llvm::any_of(statement->children(), condition_calls);
}

void SimulationPolicy::check(Stmt const& statement, LoopRegion region) {
    auto const location{statement.getBeginLoc()};
    if (auto const* loop{dyn_cast<ForStmt>(&statement)}) {
        if (context_.is_first_party(location) &&
            context_.translation_unit(location).is_simulation() &&
            (condition_calls(loop->getCond()) ||
             condition_calls(loop->getConditionVariableDeclStmt()))) {
            context_.report(loop->getForLoc(), diag::warn_ioj_loop_condition_call);
        }
        return;
    }

    if (auto const* range{dyn_cast<CXXForRangeStmt>(&statement)}) {
        // RAV skips the compiler-provided range variable initializer. A conversion
        // constructor here still runs once per iteration.
        auto const* variable{range->getLoopVariable()};
        if (variable && variable->hasInit()) {
            if (auto const* construction{
                    dyn_cast<CXXConstructExpr>(variable->getInit()->IgnoreImplicit())}) {
                check_view(*construction);
            }
        }
        return;
    }

    if (region == LoopRegion::non_repeating ||
        !isa<CallExpr, CXXConstructExpr, InitListExpr, CXXParenListInitExpr>(statement)) {
        return;
    }
    auto const& expression{cast<Expr>(statement)};
    if (expression.IgnoreUnlessSpelledInSource() == &expression) {
        check_view(expression);
    }
}

void SimulationPolicy::check_view(Expr const& expression) {
    auto const location{expression.getBeginLoc()};
    if (location.isMacroID()) {
        return;
    }
    auto const owner{context_.ownership(location)};
    if (!owner.is_simulation() || !owner.is_implementation()) {
        return;
    }
    auto const type{expression.getType()};
    if (type.isNull() || !is_view_record(type.getNonReferenceType()->getAsCXXRecordDecl())) {
        return;
    }
    if (auto const* call{dyn_cast<CallExpr>(&expression)}) {
        context_.report(call->getExprLoc(), diag::warn_ioj_loop_view_accessor_call);
        return;
    }
    if (auto const* list{dyn_cast<InitListExpr>(&expression)}) {
        auto const* record{list->getType()->getAsCXXRecordDecl()};
        if (!record || !record->isAggregate() ||
            (list->getNumInits() == 1 && list->getInit(0) &&
             context_.ast().hasSameUnqualifiedType(list->getType(), list->getInit(0)->getType()))) {
            return;
        }
    }
    if (auto const* construction{dyn_cast<CXXConstructExpr>(&expression)}) {
        if (construction->getConstructor()->isCopyOrMoveConstructor()) {
            return;
        }
        // Clang locates an omitted aggregate member's default construction at '}'.
        Token token;
        if (!Lexer::getRawToken(
                location, token, context_.ast().getSourceManager(), context_.ast().getLangOpts()) &&
            token.is(tok::r_brace)) {
            return;
        }
    }
    context_.report(location, diag::warn_ioj_loop_view_construction);
}

}
