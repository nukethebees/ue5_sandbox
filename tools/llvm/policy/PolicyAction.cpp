#include "PolicyAction.hpp"

#include "PolicyContext.hpp"
#include "PolicyRestrictions.hpp"
#include "RestrictedTypes.hpp"
#include "SimulationPolicy.hpp"

#include <clang/AST/ASTConsumer.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclGroup.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/StmtCXX.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/DiagnosticFrontend.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendPluginRegistry.h>
#include <clang/Lex/MacroInfo.h>
#include <clang/Lex/PPCallbacks.h>
#include <clang/Lex/Preprocessor.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/SetVector.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/SaveAndRestore.h>
#include <llvm/Support/TimeProfiler.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace clang::ioj {

// An external header can contain first-party declarations through an include or a
// macro. Record the few such files while Clang still has the include/expansion chain.
class SourceBoundaries final : public PPCallbacks {
  public:
    explicit SourceBoundaries(PolicyContext& context)
        : context_{context}
        , sources_{context.ast().getSourceManager()} {}

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
    void InclusionDirective(SourceLocation location,
                            Token const&,
                            llvm::StringRef filename,
                            bool,
                            CharSourceRange,
                            OptionalFileEntryRef file,
                            llvm::StringRef,
                            llvm::StringRef,
                            Module const*,
                            bool,
                            SrcMgr::CharacteristicKind) override {
        if (auto const index{context_.restrictions().include_index(filename)};
            index && file && context_.is_first_party(location)) {
            restricted_includes_.push_back({location, *index});
        }
    }

    void LexedFileChanged(FileID file,
                          LexedFileChangeReason reason,
                          SrcMgr::CharacteristicKind,
                          FileID,
                          SourceLocation) override {
        if (reason == LexedFileChangeReason::EnterFile &&
            context_.is_first_party(sources_.getLocForStartOfFile(file))) {
            mark_enclosing_files(sources_.getIncludeLoc(file));
        }
    }

    void MacroExpands(Token const&,
                      MacroDefinition const& definition,
                      SourceRange range,
                      MacroArgs const*) override {
        auto const* macro{definition.getMacroInfo()};
        if (macro && context_.is_first_party(macro->getDefinitionLoc())) {
            mark_enclosing_files(range.getBegin());
        }
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

    void report_restricted_includes() {
        for (auto const& include : restricted_includes_) {
            context_.report(include.location,
                            diag::warn_ioj_restricted_includes,
                            include.index,
                            context_.restrictions().include_name(include.index));
        }
    }

    bool can_prune(Decl const& declaration) {
        auto const location{declaration.getBeginLoc()};
        if (location.isInvalid() || context_.is_first_party(location)) {
            return false;
        }
        auto const expansion{sources_.getExpansionLoc(location)};
        if (location.isMacroID() && context_.is_first_party(expansion)) {
            return false;
        }
        return !mixed_files_.contains(sources_.getFileID(expansion));
    }

  private:
    void mark_enclosing_files(SourceLocation location) {
        while (location.isValid()) {
            location = sources_.getExpansionLoc(location);
            if (context_.is_first_party(location)) {
                break;
            }
            auto const file{sources_.getFileID(location)};
            if (!mixed_files_.insert(file).second) {
                break;
            }
            location = sources_.getIncludeLoc(file);
        }
    }

    PolicyContext& context_;
    SourceManager& sources_;
    llvm::DenseSet<FileID> mixed_files_;
    llvm::SmallVector<RestrictedInclude, 4> restricted_includes_;
};

static bool optional_type(QualType type) {
    auto const canonical{type.getCanonicalType()};
    NamedDecl const* declaration{};
    if (auto const* record{canonical->getAsCXXRecordDecl()}) {
        declaration = record;
    } else if (auto const* specialization{
                   dyn_cast<TemplateSpecializationType>(canonical.getTypePtr())}) {
        declaration = specialization->getTemplateName().getAsTemplateDecl();
    }
    return declaration && declaration->getIdentifier() && declaration->getName() == "optional" &&
           declaration->getDeclContext()->isStdNamespace();
}

static bool memory_resource_override(CXXMethodDecl const* method) {
    auto const* record{method->getParent()};
    if (!record->getIdentifier() || record->getName() != "memory_resource") {
        return false;
    }
    auto const* pmr{dyn_cast<NamespaceDecl>(record->getDeclContext())};
    return pmr && pmr->getIdentifier() && pmr->getName() == "pmr" &&
           pmr->getDeclContext()->isStdNamespace();
}

static bool lowercase(char value) {
    return value >= 'a' && value <= 'z';
}
static bool uppercase(char value) {
    return value >= 'A' && value <= 'Z';
}
static bool digit(char value) {
    return value >= '0' && value <= '9';
}

static bool snake_case(llvm::StringRef name) {
    if (name.empty() || !lowercase(name.front())) {
        return false;
    }

    bool word_start{};
    for (char const value : name) {
        if (!(lowercase(value) || digit(value) || (value == '_' && !word_start))) {
            return false;
        }
        word_start = value == '_';
    }
    return !word_start;
}

static bool pascal_case(llvm::StringRef name) {
    return !name.empty() && uppercase(name.front()) && llvm::all_of(name, [](char value) {
        return lowercase(value) || uppercase(value) || digit(value);
    });
}

static bool foreign_opaque_type(TagDecl const& declaration) {
    if (!declaration.getDeclContext()->isTranslationUnit() ||
        declaration.isThisDeclarationADefinition()) {
        return false;
    }
    auto const name{declaration.getName()};
    return name == "SDL_Window" || name == "s7_scheme" || name == "s7_cell";
}

static bool recursive_visitor_hook(CXXMethodDecl const& method) {
    return llvm::any_of(method.getParent()->bases(), [&](CXXBaseSpecifier const& base) {
        auto const* record{base.getType()->getAsCXXRecordDecl()};
        if (!record || !record->getIdentifier() || record->getName() != "RecursiveASTVisitor") {
            return false;
        }
        auto const* scope{dyn_cast<NamespaceDecl>(record->getDeclContext())};
        return scope && scope->getName() == "clang" &&
               scope->getDeclContext()->isTranslationUnit() &&
               !record->lookup(method.getDeclName()).empty();
    });
}

class PolicyVisitor final : public RecursiveASTVisitor<PolicyVisitor> {
  public:
    PolicyVisitor(PolicyContext& context, SourceBoundaries& boundaries)
        : context_{context}
        , boundaries_{boundaries}
        , types_{context}
        , simulation_{context} {}

    bool shouldVisitTemplateInstantiations() const { return true; }

    bool TraverseDecl(Decl* declaration) {
        if (!declaration || boundaries_.can_prune(*declaration)) {
            return true;
        }
        llvm::SaveAndRestore restore(loop_region_);
        if (isa<FunctionDecl, RecordDecl>(declaration)) {
            loop_region_ = LoopRegion::non_repeating;
        }
        types_.enter(*declaration);
        auto const result{RecursiveASTVisitor::TraverseDecl(declaration)};
        types_.leave();
        return result;
    }

    bool dataTraverseStmtPre(Stmt* statement) {
        auto const* parent{statements_.empty() ? nullptr : statements_.back().statement};
        statements_.push_back({statement, loop_region_});
        loop_region_ = SimulationPolicy::child_region(parent, *statement, loop_region_);
        types_.enter(*statement);
        simulation_.check(*statement, loop_region_);
        return true;
    }

    bool dataTraverseStmtPost(Stmt*) {
        types_.leave();
        loop_region_ = statements_.back().parent_region;
        statements_.pop_back();
        return true;
    }

    bool VisitFieldDecl(FieldDecl* field) {
        auto const* record{dyn_cast<CXXRecordDecl>(field->getParent())};
        check_variable_name(*field, field->getType());
        if (owned_name(*field) &&
            (field->getAccess() == AS_private || field->getAccess() == AS_protected) &&
            !field->getName().ends_with("_")) {
            context_.report(field->getLocation(), diag::warn_ioj_field_suffix);
        }

        if (!field->isImplicit() && record && !record->isUnion() && !record->isLambda()) {
            auto const location{field->getBeginLoc()};
            if (field->getType()->isBooleanType()) {
                context_.report(location, diag::warn_ioj_bool_member);
            } else if (optional_type(field->getType())) {
                context_.report(location, diag::warn_ioj_optional_member);
            }
        }
        return true;
    }

    bool VisitVarDecl(VarDecl* variable) {
        if (variable == variable->getCanonicalDecl()) {
            check_variable_name(*variable, variable->getType());
        }
        return true;
    }

    bool VisitBindingDecl(BindingDecl* binding) {
        // Expansion statements give their synthesized bindings the decomposition's location.
        if (binding->getLocation() != binding->getDecomposedDecl()->getLocation()) {
            check_variable_name(*binding, binding->getType());
        }
        return true;
    }

    bool VisitFunctionDecl(FunctionDecl* function) {
        if (function == function->getCanonicalDecl() && owned_name(*function) &&
            !snake_case(function->getName())) {
            auto const* method{dyn_cast<CXXMethodDecl>(function)};
            if (!method ||
                (method->size_overridden_methods() == 0 && !recursive_visitor_hook(*method))) {
                context_.report(function->getLocation(), diag::warn_ioj_snake_case);
            }
        }
        return true;
    }

    bool VisitCXXMethodDecl(CXXMethodDecl* method) {
        auto const location{method->getBeginLoc()};
        if (!method->isImplicit() && method->isVirtual() && !expansion_owner(location).is_test() &&
            !llvm::any_of(method->overridden_methods(), memory_resource_override)) {
            context_.report(location, diag::warn_ioj_virtual);
        }
        return true;
    }

    bool VisitRecordDecl(RecordDecl* record) {
        check_type_name(*record);
        if (record->isUnion() && !record->isImplicit()) {
            context_.report(record->getBeginLoc(), diag::warn_ioj_union_declaration);
        }
        return true;
    }

    bool VisitEnumDecl(EnumDecl* enumeration) {
        check_type_name(*enumeration);
        return true;
    }

    bool VisitMemberExpr(MemberExpr* member) {
        auto type{member->getBase()->getType()};
        if (member->isArrow() && type->isPointerType()) {
            type = type->getPointeeType();
        }
        if (type->isUnionType()) {
            auto const location{member->getMemberLoc().isValid() ? member->getMemberLoc()
                                                                 : member->getBeginLoc()};
            context_.report(location, diag::warn_ioj_union_access);
        }
        return true;
    }

    bool VisitDeclRefExpr(DeclRefExpr* reference) {
        auto const* declaration{reference->getDecl()};
        if (isa<VarDecl>(declaration)) {
            auto const& restrictions{context_.restrictions()};
            if (auto const index{restrictions.variable_index(*declaration)}) {
                context_.report(reference->getLocation(),
                                diag::warn_ioj_restricted_variables,
                                *index,
                                restrictions.variable_name(*index));
            }
        } else if (auto const index{restricted_function(declaration)}) {
            report_function(reference->getBeginLoc(), *index);
        }
        return true;
    }

    bool VisitUnresolvedLookupExpr(UnresolvedLookupExpr* lookup) {
        if (!lookup->getQualifier() || !lookup->getNumDecls()) {
            return true;
        }

        // A qualified overload set can import distinct names through using declarations.
        llvm::SmallSetVector<unsigned, 4> indexes;
        for (auto const* candidate : lookup->decls()) {
            auto const index{restricted_function(candidate)};
            if (!index) {
                return true;
            }
            indexes.insert(*index);
        }

        for (auto index : indexes) {
            report_function(lookup->getBeginLoc(), index);
        }
        return true;
    }

    bool VisitCXXTryStmt(CXXTryStmt* statement) { return exception(statement->getTryLoc()); }
    bool VisitCXXCatchStmt(CXXCatchStmt* statement) { return exception(statement->getCatchLoc()); }
    bool VisitCXXThrowExpr(CXXThrowExpr* expression) {
        return exception(expression->getThrowLoc());
    }

    bool VisitCallExpr(CallExpr* call) {
        auto const* callee{call->getDirectCallee()};
        if (callee && callee->getIdentifier() &&
            (callee->getName() == "rethrow_exception" ||
             callee->getName() == "throw_with_nested") &&
            callee->getDeclContext()->isStdNamespace()) {
            return exception(call->getBeginLoc());
        }
        return true;
    }

  private:
    bool owned_name(NamedDecl const& declaration) {
        if (declaration.isImplicit() || !declaration.getIdentifier() ||
            declaration.isInStdNamespace()) {
            return false;
        }
        auto const location{declaration.getLocation()};
        auto const& sources{context_.ast().getSourceManager()};
        return context_.is_first_party(location) &&
               (!location.isMacroID() ||
                context_.is_first_party(sources.getExpansionLoc(location)));
    }

    void check_variable_name(NamedDecl const& declaration, QualType type) {
        if (!owned_name(declaration)) {
            return;
        }
        auto const name{declaration.getName()};
        auto stem{name};
        stem.consume_back("_");
        auto const location{declaration.getLocation()};
        if (!snake_case(stem)) {
            context_.report(location, diag::warn_ioj_snake_case);
        }
        if (name.starts_with("b_") && !type.isNull() &&
            type.getNonReferenceType()->isBooleanType()) {
            context_.report(location, diag::warn_ioj_bool_prefix);
        }
    }

    void check_type_name(TagDecl const& declaration) {
        if (&declaration == declaration.getCanonicalDecl() && owned_name(declaration) &&
            !pascal_case(declaration.getName()) && !foreign_opaque_type(declaration)) {
            context_.report(declaration.getLocation(), diag::warn_ioj_pascal_case);
        }
    }

    struct StatementFrame {
        Stmt const* statement;
        LoopRegion parent_region;
    };

    SourceOwnership expansion_owner(SourceLocation location) {
        return context_.ownership(context_.ast().getSourceManager().getExpansionLoc(location));
    }

    bool exception(SourceLocation location) {
        if (!expansion_owner(location).is_lispb()) {
            context_.report(location, diag::warn_ioj_exceptions);
        }
        return true;
    }

    std::optional<unsigned> restricted_function(NamedDecl const* declaration) const {
        declaration = declaration->getUnderlyingDecl();
        if (auto const* templated{dyn_cast<FunctionTemplateDecl>(declaration)}) {
            declaration = templated->getTemplatedDecl();
        }
        if (!isa<FunctionDecl>(declaration)) {
            return std::nullopt;
        }
        return context_.restrictions().function_index(*declaration);
    }

    void report_function(SourceLocation location, unsigned index) {
        context_.report(location,
                        diag::warn_ioj_restricted_functions,
                        index,
                        context_.restrictions().function_name(index));
    }

    PolicyContext& context_;
    SourceBoundaries& boundaries_;
    RestrictedTypes types_;
    SimulationPolicy simulation_;
    llvm::SmallVector<StatementFrame, 32> statements_;
    LoopRegion loop_region_{LoopRegion::non_repeating};
};

class PolicyConsumer final : public ASTConsumer {
  public:
    PolicyConsumer(CompilerInstance& compiler, PolicyOptions&& options)
        : context_{compiler.getASTContext(), std::move(options)} {
        auto boundaries{std::make_unique<SourceBoundaries>(context_)};
        boundaries_ = boundaries.get();
        compiler.getPreprocessor().addPPCallbacks(std::move(boundaries));
    }

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
    void HandleTranslationUnit(ASTContext& ast) override {
        if (ast.getDiagnostics().hasErrorOccurred()) {
            return;
        }
        llvm::TimeTraceScope trace{"IOJ policy traversal"};
        PolicyVisitor visitor{context_, *boundaries_};
        // PCH declarations were checked when serialised. Examine local roots and
        // specializations used by this TU without loading the whole external AST.
        for (auto* declaration : ast.getTranslationUnitDecl()->noload_decls()) {
            visitor.TraverseDecl(declaration);
        }
        for (auto* declaration : imported_instantiations_) {
            visitor.TraverseDecl(declaration);
        }
        boundaries_->report_restricted_includes();
    }

    // Sema reports instantiated record definitions here.
    void HandleTagDeclDefinition(TagDecl* declaration) override {
        remember_imported_instantiation(declaration);
    }

    // Sema reports instantiated functions here.
    bool HandleTopLevelDecl(DeclGroupRef group) override {
        for (auto* declaration : group) {
            remember_imported_instantiation(declaration);
        }
        return true;
    }
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

  private:
    void remember_imported_instantiation(Decl* declaration) {
        auto const location{declaration->getBeginLoc()};
        if (location.isValid() && !declaration->isFromASTFile() &&
            context_.ast().getSourceManager().isLoadedSourceLocation(location) &&
            context_.is_first_party(location)) {
            imported_instantiations_.insert(declaration);
        }
    }

    PolicyContext context_;
    SourceBoundaries* boundaries_{};
    llvm::SmallSetVector<Decl*, 8> imported_instantiations_;
};

#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
bool PolicyAction::ParseArgs(CompilerInstance const& compiler,
                             std::vector<std::string> const& arguments) {
    auto& diagnostics{compiler.getDiagnostics()};
    auto const invalid_config_argument{[&]() {
        auto const id{diagnostics.getCustomDiagID(
            DiagnosticsEngine::Error,
            "ioj-policy requires exactly one nonempty config=<path> argument")};
        diagnostics.Report(id);
        return false;
    }};

    llvm::StringRef config;
    llvm::StringRef config_sha256;
    for (auto const& argument : arguments) {
        llvm::StringRef value{argument};
        if (value.consume_front("config=")) {
            if (value.empty() || !config.empty()) {
                return invalid_config_argument();
            }
            config = value;
        } else if (config_sha256.empty() && value.consume_front("config-sha256=") &&
                   !value.empty()) {
            config_sha256 = value;
        } else if (options_.native_root.empty() && value.consume_front("native-root=") &&
                   !value.empty()) {
            options_.native_root = value.str();
        } else if (value.consume_front("generated-root=") && !value.empty()) {
            options_.generated_roots.push_back(value.str());
        } else {
            auto const id{diagnostics.getCustomDiagID(DiagnosticsEngine::Error,
                                                      "invalid ioj-policy argument '%0'")};
            diagnostics.Report(id) << argument;
            return false;
        }
    }
    if (config.empty()) {
        return invalid_config_argument();
    }

    auto restrictions{PolicyRestrictions::load(config, config_sha256, compiler.getPreprocessor())};
    if (!restrictions) {
        auto const id{diagnostics.getCustomDiagID(DiagnosticsEngine::Error,
                                                  "invalid ioj-policy configuration '%0': %1")};
        diagnostics.Report(id) << config << llvm::toString(restrictions.takeError());
        return false;
    }
    options_.restrictions = std::move(*restrictions);
    return true;
}

std::unique_ptr<ASTConsumer> PolicyAction::CreateASTConsumer(CompilerInstance& compiler,
                                                             llvm::StringRef) {
    return std::make_unique<PolicyConsumer>(compiler, std::move(options_));
}
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

static FrontendPluginRegistry::Add<PolicyAction> registration{"ioj-policy",
                                                              "enforce native C++ policy"};

}
