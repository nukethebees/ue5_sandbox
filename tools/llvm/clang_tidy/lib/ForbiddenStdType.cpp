#include "ForbiddenStdType.hpp"

#include <clang/AST/DeclTemplate.h>
#include <clang/AST/ParentMapContext.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/SmallPtrSet.h>
#include <llvm/ADT/STLExtras.h>

namespace clang::tidy::ioj {

static bool is_standard_declaration(NamedDecl const& declaration) {
    auto const* context{declaration.getDeclContext()};
    while (context->isInlineNamespace()) {
        context = context->getParent();
    }
    return context->isStdNamespace();
}

static bool is_forbidden_template(TemplateDecl const* declaration, llvm::StringRef forbidden) {
    if (!declaration || !isa<ClassTemplateDecl>(declaration) || !declaration->getIdentifier() ||
        declaration->getName() != forbidden) {
        return false;
    }
    return is_standard_declaration(*declaration);
}

// std::regex is the narrow-character specialization with the standard traits.
static bool is_std_regex(ClassTemplateSpecializationDecl const& record) {
    if (!is_forbidden_template(record.getSpecializedTemplate(), "basic_regex")) {
        return false;
    }
    auto const& arguments{record.getTemplateArgs()};
    auto const& context{record.getASTContext()};
    if (!context.hasSameType(arguments[0].getAsType(), context.CharTy)) {
        return false;
    }
    auto const* traits{dyn_cast_or_null<ClassTemplateSpecializationDecl>(
        arguments[1].getAsType()->getAsCXXRecordDecl())};
    return traits && is_forbidden_template(traits->getSpecializedTemplate(), "regex_traits") &&
           context.hasSameType(traits->getTemplateArgs()[0].getAsType(), context.CharTy);
}

static bool contains_type(QualType type,
                          llvm::StringRef forbidden,
                          llvm::SmallPtrSetImpl<Type const*>& visited);

static bool is_std_implementation(TemplateDecl const& declaration) {
    auto const* identifier{declaration.getIdentifier()};
    if (!identifier || !isReservedInAllContexts(
                           identifier->isReserved(declaration.getASTContext().getLangOpts()))) {
        return false;
    }
    for (auto const* context{declaration.getDeclContext()}; context;
         context = context->getParent()) {
        if (context->isStdNamespace()) {
            return true;
        }
    }
    return false;
}

static bool is_standard_allocator_argument(TemplateArgument const& argument) {
    if (argument.getKind() != TemplateArgument::Type) {
        return false;
    }
    auto const type{argument.getAsType().getCanonicalType()};
    if (auto const* dependent{dyn_cast<TemplateSpecializationType>(type.getTypePtr())}) {
        return is_forbidden_template(dependent->getTemplateName().getAsTemplateDecl(), "allocator");
    }
    auto const* record{type->getAsCXXRecordDecl()};
    auto const* allocator{dyn_cast_or_null<ClassTemplateSpecializationDecl>(record)};
    return allocator && is_forbidden_template(allocator->getSpecializedTemplate(), "allocator");
}

static bool contains_argument(TemplateArgument const& argument,
                              llvm::StringRef forbidden,
                              llvm::SmallPtrSetImpl<Type const*>& visited) {
    if (argument.getKind() == TemplateArgument::Type) {
        return contains_type(argument.getAsType(), forbidden, visited);
    }
    if (argument.getKind() == TemplateArgument::Template) {
        return is_forbidden_template(argument.getAsTemplate().getAsTemplateDecl(), forbidden);
    }
    if (argument.getKind() == TemplateArgument::Pack) {
        for (auto const& element : argument.pack_elements()) {
            if (contains_argument(element, forbidden, visited)) {
                return true;
            }
        }
    }
    return false;
}

static bool contains_type(QualType type,
                          llvm::StringRef forbidden,
                          llvm::SmallPtrSetImpl<Type const*>& visited) {
    if (type.isNull()) {
        return false;
    }
    auto const* canonical{type.getCanonicalType().getTypePtr()};
    if (!visited.insert(canonical).second) {
        return false;
    }

    if (forbidden == "union" && canonical->isUnionType()) {
        return true;
    }
    if (auto const pointee{canonical->getPointeeType()}; !pointee.isNull()) {
        return contains_type(pointee, forbidden, visited);
    }
    if (auto const* member{dyn_cast<MemberPointerType>(canonical)}) {
        return contains_type(member->getPointeeType(), forbidden, visited);
    }
    if (auto const* array{dyn_cast<ArrayType>(canonical)}) {
        return contains_type(array->getElementType(), forbidden, visited);
    }
    if (auto const* function{dyn_cast<FunctionType>(canonical)}) {
        if (contains_type(function->getReturnType(), forbidden, visited)) {
            return true;
        }
        if (auto const* prototype{dyn_cast<FunctionProtoType>(function)}) {
            for (auto parameter : prototype->param_types()) {
                if (contains_type(parameter, forbidden, visited)) {
                    return true;
                }
            }
        }
    }

    TemplateDecl const* declaration{};
    llvm::ArrayRef<TemplateArgument> arguments;
    auto const* record{canonical->getAsCXXRecordDecl()};
    if (auto const* specialization{dyn_cast_or_null<ClassTemplateSpecializationDecl>(record)}) {
        if (forbidden == "regex" && is_std_regex(*specialization)) {
            return true;
        }
        declaration = specialization->getSpecializedTemplate();
        arguments = specialization->getTemplateArgs().asArray();
    } else if (auto const* specialization{dyn_cast<TemplateSpecializationType>(canonical)}) {
        declaration = specialization->getTemplateName().getAsTemplateDecl();
        arguments = specialization->template_arguments();
    } else if (record && record->getIdentifier() && record->getName() == forbidden &&
               is_standard_declaration(*record)) {
        return true;
    }
    if (is_forbidden_template(declaration, forbidden)) {
        return true;
    }
    if (declaration && is_std_implementation(*declaration)) {
        return false;
    }
    auto const argument_count{arguments.size()};
    for (std::size_t index{}; index < argument_count; ++index) {
        // A map's default allocator mentions pair even when the caller never uses it.
        if (declaration && is_standard_declaration(*declaration) &&
            is_standard_allocator_argument(arguments[index])) {
            auto const* parameters{declaration->getTemplateParameters()};
            if (index < parameters->size()) {
                auto const* parameter{dyn_cast<TemplateTypeParmDecl>(parameters->getParam(index))};
                if (parameter && parameter->hasDefaultArgument()) {
                    continue;
                }
            }
        }
        if (contains_argument(arguments[index], forbidden, visited)) {
            return true;
        }
    }
    return false;
}

static bool contains_forbidden_std_type(QualType type, llvm::StringRef forbidden) {
    llvm::SmallPtrSet<Type const*, 16> visited;
    return contains_type(type, forbidden, visited);
}

static QualType declaration_type(Decl const& declaration) {
    if (auto const* variable{dyn_cast<VarDecl>(&declaration)}) {
        return variable->getType();
    }
    if (auto const* field{dyn_cast<FieldDecl>(&declaration)}) {
        return field->getType();
    }
    if (auto const* alias{dyn_cast<TypedefNameDecl>(&declaration)}) {
        return alias->getUnderlyingType();
    }
    if (auto const* function{dyn_cast<FunctionDecl>(&declaration)}) {
        if (auto const* method{dyn_cast<CXXMethodDecl>(function)};
            method && method->getParent()->isLambda()) {
            return {};
        }
        return function->getReturnType();
    }
    return {};
}

static bool is_user_source(SourceLocation location, SourceManager const& sources) {
    return location.isValid() && !sources.isInSystemHeader(sources.getSpellingLoc(location));
}

static bool is_product(llvm::StringRef forbidden) {
    return forbidden == "pair" || forbidden == "tuple";
}

static bool is_product_factory(NamedDecl const* function, llvm::StringRef forbidden) {
    if (!function || !function->getIdentifier() || !is_standard_declaration(*function)) {
        return false;
    }
    auto const name{function->getName()};
    return (forbidden == "pair" && name == "make_pair") ||
           (forbidden == "tuple" && (name == "make_tuple" || name == "tie" ||
                                     name == "forward_as_tuple" || name == "tuple_cat"));
}

static bool is_direct_product(QualType type, llvm::StringRef forbidden) {
    auto const* record{type.isNull() ? nullptr : type.getNonReferenceType()->getAsCXXRecordDecl()};
    auto const* product{dyn_cast_or_null<ClassTemplateSpecializationDecl>(record)};
    return product && is_forbidden_template(product->getSpecializedTemplate(), forbidden);
}

static bool deduced_product_local(VarDecl const& var, llvm::StringRef forbidden) {
    return !isa<ParmVarDecl>(var) && var.hasLocalStorage() &&
           var.getType()->getContainedAutoType() && is_direct_product(var.getType(), forbidden);
}

static bool owns_declaration(Decl const& declaration,
                             llvm::StringRef forbidden,
                             SourceManager const& sources) {
    if (declaration.isImplicit() || !is_user_source(declaration.getBeginLoc(), sources) ||
        !contains_forbidden_std_type(declaration_type(declaration), forbidden)) {
        return false;
    }
    auto const* var{dyn_cast<VarDecl>(&declaration)};
    if (!var || !is_product(forbidden) || !deduced_product_local(*var, forbidden)) {
        return true;
    }
    // Keep a direct factory diagnostic on the declaration for line-based suppressions.
    auto const* init{var->getInit()};
    if (!init) {
        return false;
    }
    init = init->IgnoreUnlessSpelledInSource();
    if (auto const* list{dyn_cast<InitListExpr>(init)}; list && list->getNumInits() == 1) {
        init = list->getInit(0)->IgnoreUnlessSpelledInSource();
    }
    auto const* call{dyn_cast<CallExpr>(init->IgnoreParens())};
    return call && is_product_factory(call->getDirectCallee(), forbidden);
}

static bool is_value_expression(Expr const& expression) {
    if (auto const* reference{dyn_cast<DeclRefExpr>(&expression)}) {
        return isa<VarDecl>(reference->getDecl());
    }
    if (auto const* member{dyn_cast<MemberExpr>(&expression)}) {
        return isa<FieldDecl, VarDecl>(member->getMemberDecl());
    }
    return isa<CXXNewExpr,
               CallExpr,
               CXXConstructExpr,
               CXXUnresolvedConstructExpr,
               ExplicitCastExpr,
               InitListExpr>(&expression);
}

static bool is_consumed(Expr const& expression, ASTContext& context) {
    for (auto const& parent : context.getParents(expression)) {
        auto const* outer{parent.get<Expr>()};
        if (!outer) {
            if (parent.get<VarDecl>() || parent.get<FieldDecl>() || parent.get<ReturnStmt>()) {
                return true;
            }
            continue;
        }
        if (auto const* cast{dyn_cast<ExplicitCastExpr>(outer)};
            cast && cast->getType()->isVoidType()) {
            continue;
        }
        if (auto const* binary{dyn_cast<BinaryOperator>(outer)};
            binary && binary->getOpcode() == BO_Comma) {
            if (binary->getRHS() == &expression && is_consumed(*outer, context)) {
                return true;
            }
            continue;
        }
        bool const transparent{isa<ParenExpr,
                                   ImplicitCastExpr,
                                   ExprWithCleanups,
                                   MaterializeTemporaryExpr,
                                   CXXBindTemporaryExpr>(outer) ||
                               (isa<ConditionalOperator>(outer) &&
                                cast<ConditionalOperator>(outer)->getCond() != &expression)};
        if (!transparent || is_consumed(*outer, context)) {
            return true;
        }
    }
    return false;
}

static bool
    owns_expression(Expr const& expression, llvm::StringRef forbidden, ASTContext& context) {
    if (!is_user_source(expression.getBeginLoc(), context.getSourceManager())) {
        return false;
    }
    if (is_product(forbidden)) {
        if (auto const* ref{dyn_cast<DeclRefExpr>(&expression)};
            ref && is_product_factory(ref->getDecl(), forbidden)) {
            return true;
        }
        if (auto const* lookup{dyn_cast<UnresolvedLookupExpr>(&expression)}) {
            return lookup->getQualifierLoc() && lookup->getNumDecls() != 0 &&
                   llvm::all_of(lookup->decls(), [&](NamedDecl const* candidate) {
                       return is_product_factory(candidate->getUnderlyingDecl(), forbidden);
                   });
        }
    }
    if (auto const* trait{dyn_cast<UnaryExprOrTypeTraitExpr>(&expression)}) {
        return trait->isArgumentType() &&
               contains_forbidden_std_type(trait->getArgumentType(), forbidden);
    }
    if (auto const* reference{dyn_cast<DeclRefExpr>(&expression)};
        reference && reference->hasExplicitTemplateArgs()) {
        llvm::SmallPtrSet<Type const*, 16> visited;
        for (auto const& argument : reference->template_arguments()) {
            if (contains_argument(argument.getArgument(), forbidden, visited)) {
                return true;
            }
        }
    }
    if (!is_value_expression(expression) ||
        !contains_forbidden_std_type(expression.getType(), forbidden)) {
        return false;
    }
    if (is_product(forbidden)) {
        // A reference can bind to a returned product through a single pair of braces.
        if (auto const* list{dyn_cast<InitListExpr>(&expression)};
            list && list->getNumInits() == 1 && list->getInit(0) &&
            context.hasSameUnqualifiedType(list->getType(), list->getInit(0)->getType())) {
            return false;
        }
        if (auto const* call{dyn_cast<CallExpr>(&expression)}) {
            auto const* op{dyn_cast<CXXOperatorCallExpr>(call)};
            if ((is_direct_product(call->getType(), forbidden) ||
                 (op && op->getOperator() == OO_Arrow &&
                  is_direct_product(call->getType()->getPointeeType(), forbidden))) &&
                !is_product_factory(call->getDirectCallee(), forbidden)) {
                return false;
            }
        }
        if (auto const* ref{dyn_cast<DeclRefExpr>(&expression)}) {
            auto const* var{dyn_cast<VarDecl>(ref->getDecl())};
            if (var && deduced_product_local(*var, forbidden)) {
                return false;
            }
        }
    }
    if (isa<DeclRefExpr, MemberExpr>(expression) && !is_consumed(expression, context)) {
        return false;
    }
    // Clang can locate an omitted aggregate field's implicit constructor at '}'.
    Token token;
    return !isa<CXXConstructExpr>(expression) ||
           Lexer::getRawToken(expression.getBeginLoc(),
                              token,
                              context.getSourceManager(),
                              context.getLangOpts()) ||
           !token.is(tok::r_brace);
}

static bool has_owner(DynTypedNode const& node,
                      llvm::StringRef forbidden,
                      ASTContext& context,
                      bool returning = false) {
    for (auto const& parent : context.getParents(node)) {
        if (auto const* function{parent.get<FunctionDecl>()}) {
            if (auto const* method{dyn_cast<CXXMethodDecl>(function)};
                returning && is_product(forbidden) && method && method->getParent()->isLambda() &&
                contains_forbidden_std_type(method->getReturnType(), forbidden)) {
                return true;
            }
            // Parameters nested in a return type's function prototype belong to
            // that return type. The function's own parameters remain independent.
            if ((returning || node.get<TypeLoc>()) &&
                owns_declaration(*function, forbidden, context.getSourceManager())) {
                return true;
            }
            continue;
        }
        if (parent.get<CXXRecordDecl>()) {
            continue;
        }
        if (auto const* lambda{parent.get<LambdaExpr>()};
            lambda && node.get<Stmt>() == lambda->getBody()) {
            if (returning && is_product(forbidden) &&
                contains_forbidden_std_type(lambda->getCallOperator()->getReturnType(),
                                            forbidden)) {
                return true;
            }
            continue;
        }
        if (auto const* declaration{parent.get<Decl>()};
            declaration && owns_declaration(*declaration, forbidden, context.getSourceManager())) {
            return true;
        }
        if (auto const* expression{parent.get<Expr>()};
            expression && owns_expression(*expression, forbidden, context)) {
            return true;
        }
        if (has_owner(parent, forbidden, context, returning || parent.get<ReturnStmt>())) {
            return true;
        }
    }
    return false;
}

void register_forbidden_std_type_matchers(ast_matchers::MatchFinder& finder,
                                          ast_matchers::MatchFinder::MatchCallback& callback) {
    using namespace ast_matchers;
    finder.addMatcher(traverse(TK_IgnoreUnlessSpelledInSource, lambdaExpr().bind("lambda")),
                      &callback);
    finder.addMatcher(
        traverse(TK_IgnoreUnlessSpelledInSource,
                 namedDecl(anyOf(varDecl(), fieldDecl(), functionDecl(), typedefNameDecl()))
                     .bind("declaration")),
        &callback);
    finder.addMatcher(traverse(TK_IgnoreUnlessSpelledInSource,
                               expr(anyOf(unaryExprOrTypeTraitExpr(),
                                          cxxNewExpr(),
                                          callExpr(),
                                          cxxConstructExpr(),
                                          cxxUnresolvedConstructExpr(),
                                          unresolvedLookupExpr(),
                                          explicitCastExpr(),
                                          initListExpr(),
                                          declRefExpr(),
                                          memberExpr()))
                                   .bind("expression")),
                      &callback);
}

SourceLocation forbidden_std_type_location(ast_matchers::MatchFinder::MatchResult const& result,
                                           llvm::StringRef forbidden) {
    if (auto const* lambda{result.Nodes.getNodeAs<LambdaExpr>("lambda")}) {
        auto const location{lambda->getBeginLoc()};
        if (is_product(forbidden) && is_user_source(location, *result.SourceManager) &&
            contains_forbidden_std_type(lambda->getCallOperator()->getReturnType(), forbidden)) {
            return result.SourceManager->getSpellingLoc(location);
        }
        return {};
    }
    if (auto const* declaration{result.Nodes.getNodeAs<NamedDecl>("declaration")}) {
        bool nested_parameter{};
        if (auto const* parameter{dyn_cast<ParmVarDecl>(declaration)}) {
            auto const* function{dyn_cast<FunctionDecl>(parameter->getDeclContext())};
            nested_parameter = !function || !llvm::is_contained(function->parameters(), parameter);
        }
        if (owns_declaration(*declaration, forbidden, *result.SourceManager) &&
            !(nested_parameter &&
              has_owner(DynTypedNode::create(*declaration), forbidden, *result.Context))) {
            // A macro can supply the type while its caller supplies only the variable name.
            auto const begin{declaration->getBeginLoc()};
            return result.SourceManager->getSpellingLoc(
                begin.isMacroID() ? begin : declaration->getLocation());
        }
        return {};
    }
    auto const* expression{result.Nodes.getNodeAs<Expr>("expression")};
    if (owns_expression(*expression, forbidden, *result.Context) &&
        !has_owner(DynTypedNode::create(*expression), forbidden, *result.Context)) {
        return result.SourceManager->getSpellingLoc(expression->getExprLoc());
    }
    return {};
}

} // namespace clang::tidy::ioj
