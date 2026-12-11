#include "RestrictedTypes.hpp"

#include "PolicyContext.hpp"

#include <clang/AST/ASTContext.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/ExprCXX.h>
#include <clang/Basic/DiagnosticFrontend.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringSwitch.h>
#include <llvm/Support/SaveAndRestore.h>
#include <llvm/Support/TimeProfiler.h>

namespace clang::ioj {
namespace restricted_types {

enum Kind : std::uint32_t {
    pair = 1U << 0,
    tuple = 1U << 1,
    variant = 1U << 2,
    deque = 1U << 3,
    list = 1U << 4,
    forward_list = 1U << 5,
    shared_ptr = 1U << 6,
    weak_ptr = 1U << 7,
    function = 1U << 8,
    move_only_function = 1U << 9,
    any = 1U << 10,
    multimap = 1U << 11,
    multiset = 1U << 12,
    future = 1U << 13,
    promise = 1U << 14,
    packaged_task = 1U << 15,
    regex = 1U << 16,
    union_type = 1U << 17,
    vector2d = 1U << 18,
    vector3d = 1U << 19,
    vector4d = 1U << 20,
    quaternion4d = 1U << 21,
    transform3d = 1U << 22,
};

inline constexpr auto double_math{vector2d | vector3d | vector4d | quaternion4d | transform3d};

struct Restriction {
    Kind kind;
    diag::kind rule;
};

inline constexpr Restriction restrictions[]{
    {pair, diag::warn_ioj_pair},
    {tuple, diag::warn_ioj_tuple},
    {variant, diag::warn_ioj_variant},
    {deque, diag::warn_ioj_deque},
    {list, diag::warn_ioj_list},
    {forward_list, diag::warn_ioj_forward_list},
    {shared_ptr, diag::warn_ioj_shared_ptr},
    {weak_ptr, diag::warn_ioj_weak_ptr},
    {function, diag::warn_ioj_function},
    {move_only_function, diag::warn_ioj_move_only_function},
    {any, diag::warn_ioj_any},
    {multimap, diag::warn_ioj_multimap},
    {multiset, diag::warn_ioj_multiset},
    {future, diag::warn_ioj_future},
    {promise, diag::warn_ioj_promise},
    {packaged_task, diag::warn_ioj_packaged_task},
    {regex, diag::warn_ioj_regex},
    {union_type, diag::warn_ioj_union},
    {vector2d, diag::warn_ioj_vector2d},
    {vector3d, diag::warn_ioj_vector3d},
    {vector4d, diag::warn_ioj_vector4d},
    {quaternion4d, diag::warn_ioj_quaternion4d},
    {transform3d, diag::warn_ioj_transform3d},
};

static llvm::StringRef standard_name(NamedDecl const* declaration) {
    if (!declaration || !declaration->getIdentifier() ||
        !declaration->getDeclContext()->isStdNamespace()) {
        return {};
    }
    return declaration->getName();
}

static std::uint32_t named_restriction(NamedDecl const* declaration) {
    return llvm::StringSwitch<std::uint32_t>(standard_name(declaration))
        .Case("pair", pair)
        .Case("tuple", tuple)
        .Case("variant", variant)
        .Case("deque", deque)
        .Case("list", list)
        .Case("forward_list", forward_list)
        .Case("shared_ptr", shared_ptr)
        .Case("weak_ptr", weak_ptr)
        .Case("function", function)
        .Case("move_only_function", move_only_function)
        .Case("any", any)
        .Case("multimap", multimap)
        .Case("multiset", multiset)
        .Case("future", future)
        .Case("promise", promise)
        .Case("packaged_task", packaged_task)
        .Default(0);
}

static llvm::StringRef ioj_name(NamedDecl const* declaration) {
    if (!declaration || !declaration->getIdentifier()) {
        return {};
    }
    auto const* owner{dyn_cast<NamespaceDecl>(declaration->getDeclContext())};
    if (!owner || !owner->getDeclContext()->isTranslationUnit() || owner->getName() != "ioj") {
        return {};
    }
    return declaration->getName();
}

static std::uint32_t double_math_restriction(TemplateDecl const* declaration,
                                             llvm::ArrayRef<TemplateArgument> arguments) {
    auto const name{ioj_name(declaration)};
    if ((name != "Vector" && name != "Quaternion") || arguments.empty() ||
        arguments.front().getKind() != TemplateArgument::Type ||
        !declaration->getASTContext().hasSameType(arguments.front().getAsType(),
                                                  declaration->getASTContext().DoubleTy)) {
        return 0;
    }
    if (name == "Quaternion") {
        return quaternion4d;
    }
    if (arguments.size() != 2 || arguments[1].getKind() != TemplateArgument::Integral) {
        return 0;
    }

    switch (arguments[1].getAsIntegral().getLimitedValue()) {
        case 2:
            return vector2d;
        case 3:
            return vector3d;
        case 4:
            return vector4d;
        default:
            return 0;
    }
}

static std::uint32_t factory_mask(NamedDecl const* callee) {
    return llvm::StringSwitch<std::uint32_t>(standard_name(callee))
        .Case("make_pair", pair)
        .Cases({"make_tuple", "tie", "forward_as_tuple", "tuple_cat"}, tuple)
        .Cases({"make_shared",
                "allocate_shared",
                "make_shared_for_overwrite",
                "allocate_shared_for_overwrite"},
               shared_ptr)
        .Cases({"static_pointer_cast",
                "dynamic_pointer_cast",
                "const_pointer_cast",
                "reinterpret_pointer_cast"},
               shared_ptr)
        .Case("make_any", any)
        .Case("async", future)
        .Default(0);
}

static bool forwards_argument(llvm::StringRef name) {
    return llvm::StringSwitch<bool>(name)
        .Cases({"move", "forward", "as_const", "get", "get_if"}, true)
        .Cases({"addressof", "to_address", "ref", "cref"}, true)
        .Default(false);
}

static bool narrow_regex(ClassTemplateSpecializationDecl const& record) {
    if (standard_name(record.getSpecializedTemplate()) != "basic_regex") {
        return false;
    }
    auto const& args{record.getTemplateArgs()};
    auto const& ast{record.getASTContext()};
    if (args.size() != 2 || args[0].getKind() != TemplateArgument::Type ||
        args[1].getKind() != TemplateArgument::Type ||
        !ast.hasSameType(args[0].getAsType(), ast.CharTy)) {
        return false;
    }
    auto const* traits{dyn_cast_or_null<ClassTemplateSpecializationDecl>(
        args[1].getAsType()->getAsCXXRecordDecl())};
    return traits && standard_name(traits->getSpecializedTemplate()) == "regex_traits" &&
           traits->getTemplateArgs().size() == 1 &&
           traits->getTemplateArgs()[0].getKind() == TemplateArgument::Type &&
           ast.hasSameType(traits->getTemplateArgs()[0].getAsType(), ast.CharTy);
}

static bool standard_implementation(TemplateDecl const& declaration) {
    auto const* name{declaration.getIdentifier()};
    if (!name ||
        !isReservedInAllContexts(name->isReserved(declaration.getASTContext().getLangOpts()))) {
        return false;
    }
    for (auto const* owner{declaration.getDeclContext()}; owner; owner = owner->getParent()) {
        if (owner->isStdNamespace()) {
            return true;
        }
    }
    return false;
}

static bool default_allocator(TemplateArgument const& argument,
                              TemplateDecl const& declaration,
                              std::uint32_t index) {
    auto const* parameters{declaration.getTemplateParameters()};
    if (!declaration.getDeclContext()->isStdNamespace() || index >= parameters->size() ||
        argument.getKind() != TemplateArgument::Type) {
        return false;
    }
    auto const* parameter{dyn_cast<TemplateTypeParmDecl>(parameters->getParam(index))};
    if (!parameter || !parameter->hasDefaultArgument()) {
        return false;
    }
    auto const type{argument.getAsType().getCanonicalType()};
    if (auto const* spec{dyn_cast<TemplateSpecializationType>(type.getTypePtr())}) {
        return standard_name(spec->getTemplateName().getAsTemplateDecl()) == "allocator";
    }
    auto const* spec{dyn_cast_or_null<ClassTemplateSpecializationDecl>(type->getAsCXXRecordDecl())};
    return spec && standard_name(spec->getSpecializedTemplate()) == "allocator";
}

} // namespace restricted_types

RestrictedTypes::RestrictedTypes(PolicyContext& policy)
    : policy_{policy} {
    frames_.emplace_back();
}

RestrictedTypes::Mask RestrictedTypes::classify(QualType type) {
    if (type.isNull() || isa<BuiltinType>(type.getTypePtr())) {
        return 0;
    }
    auto const* key{type.getTypePtr()};
    auto const found{classifications_.find(key)};
    if (found != classifications_.end()) {
        return found->second;
    }
    llvm::TimeTraceScope trace{"IOJ classify restricted type"};
    llvm::SmallPtrSet<Type const*, 16> visited;
    auto const mask{inspect(type, visited)};
    // Cache only the complete root result. A cyclic subtree's partial mask depends on
    // which of its ancestors have already been visited in this inspection.
    classifications_.try_emplace(key, mask);
    return mask;
}

RestrictedTypes::Mask RestrictedTypes::inspect_argument(TemplateArgument const& argument,
                                                        VisitedTypes& visited) {
    switch (argument.getKind()) {
        case TemplateArgument::Type:
            return inspect(argument.getAsType(), visited);
        case TemplateArgument::Template:
        case TemplateArgument::TemplateExpansion:
            return restricted_types::named_restriction(
                argument.getAsTemplateOrTemplatePattern().getAsTemplateDecl());
        case TemplateArgument::Pack: {
            Mask mask{};
            for (auto const& element : argument.pack_elements()) {
                mask |= inspect_argument(element, visited);
            }
            return mask;
        }
        default:
            return 0;
    }
}

RestrictedTypes::Mask RestrictedTypes::inspect(QualType type, VisitedTypes& visited) {
    if (type.isNull() || isa<BuiltinType>(type.getTypePtr())) {
        return 0;
    }
    auto const* spelling{type.getTypePtr()};
    if (!visited.insert(spelling).second) {
        return 0;
    }
    auto const known{classifications_.find(spelling)};
    if (known != classifications_.end()) {
        return known->second;
    }
    if (auto const* pointer{dyn_cast<PointerType>(spelling)}) {
        return inspect(pointer->getPointeeType(), visited);
    }
    if (auto const* reference{dyn_cast<ReferenceType>(spelling)}) {
        return inspect(reference->getPointeeType(), visited);
    }
    if (auto const* member{dyn_cast<MemberPointerType>(spelling)}) {
        return inspect(member->getPointeeType(), visited);
    }
    if (auto const* array{dyn_cast<ArrayType>(spelling)}) {
        return inspect(array->getElementType(), visited);
    }
    if (auto const* function{dyn_cast<FunctionType>(spelling)}) {
        auto mask{inspect(function->getReturnType(), visited)};
        if (auto const* prototype{dyn_cast<FunctionProtoType>(function)}) {
            for (auto parameter : prototype->param_types()) {
                mask |= inspect(parameter, visited);
            }
        }
        return mask;
    }
    if (auto const* expansion{dyn_cast<PackExpansionType>(spelling)}) {
        return inspect(expansion->getPattern(), visited);
    }

    TemplateDecl const* declaration{};
    llvm::ArrayRef<TemplateArgument> arguments;
    Mask mask{};
    if (auto const* spec{dyn_cast<TemplateSpecializationType>(spelling)}) {
        declaration = spec->getTemplateName().getAsTemplateDecl();
        arguments = spec->template_arguments();
        // An alias can erase an explicitly written argument (Tag<pair<int,int>> -> int).
        // Conversely a standard adapter can acquire a restricted default (queue<int> -> deque).
        // Fold the written arguments and the semantic type into this spelling's own cache entry.
        auto const desugared{spec->desugar()};
        if (desugared.getTypePtr() != spelling) {
            mask = inspect(desugared, visited);
        }
    } else {
        auto const desugared{spelling->getLocallyUnqualifiedSingleStepDesugaredType()};
        if (desugared.getTypePtr() != spelling) {
            return inspect(desugared, visited);
        }
        auto const* record{spelling->getAsCXXRecordDecl()};
        mask = spelling->isUnionType() ? restricted_types::union_type : 0U;
        if (auto const* spec{dyn_cast_or_null<ClassTemplateSpecializationDecl>(record)}) {
            declaration = spec->getSpecializedTemplate();
            arguments = spec->getTemplateArgs().asArray();
            if (restricted_types::narrow_regex(*spec)) {
                mask |= restricted_types::regex;
            }
        } else {
            if (restricted_types::ioj_name(record) == "Transform3d") {
                mask |= restricted_types::transform3d;
            }
            return mask | restricted_types::named_restriction(record);
        }
    }

    mask |= restricted_types::named_restriction(declaration);
    mask |= restricted_types::double_math_restriction(declaration, arguments);
    if (declaration && restricted_types::standard_implementation(*declaration)) {
        return mask;
    }
    auto const count{arguments.size()};
    for (std::uint32_t i{}; i < count; ++i) {
        // For example, map's default allocator mentions a pair absent from authored code.
        if (!declaration || !restricted_types::default_allocator(arguments[i], *declaration, i)) {
            mask |= inspect_argument(arguments[i], visited);
        }
    }
    return mask;
}

static bool deduced_local(VarDecl const& variable) {
    return variable.hasLocalStorage() && !isa<ParmVarDecl>(variable) &&
           (variable.getType()->getContainedAutoType() || isa<DecompositionDecl>(variable));
}

RestrictedTypes::Provenance RestrictedTypes::local_provenance(VarDecl const& variable) {
    if (!deduced_local(variable) || invalidated_.contains(&variable)) {
        return Provenance::unproven;
    }
    if (read_dependencies_) {
        read_dependencies_->push_back(&variable);
    }
    auto const known{snapshots_.find(&variable)};
    if (known != snapshots_.end()) {
        return known->second;
    }
    if (!resolving_.insert(&variable).second) {
        return Provenance::unproven;
    }
    auto const result{value_provenance(variable.getInit())};
    resolving_.erase(&variable);
    // Copies retain the value received at initialisation. References follow the source
    // storage, including later writes to it or through an alias.
    if (!variable.getType()->isReferenceType() && !variable.getType()->isPointerType()) {
        snapshots_.try_emplace(&variable, result);
    }
    return result;
}

RestrictedTypes::Provenance RestrictedTypes::value_provenance(Expr const* expression) {
    if (!expression) {
        return Provenance::unproven;
    }
    expression = expression->IgnoreParenImpCasts();
    if (auto const* cleanups{dyn_cast<ExprWithCleanups>(expression)}) {
        return value_provenance(cleanups->getSubExpr());
    }
    if (auto const* temporary{dyn_cast<CXXBindTemporaryExpr>(expression)}) {
        return value_provenance(temporary->getSubExpr());
    }
    if (auto const* reference{dyn_cast<DeclRefExpr>(expression)}) {
        if (auto const* binding{dyn_cast<BindingDecl>(reference->getDecl())}) {
            return local_provenance(*binding->getDecomposedDecl());
        }
        auto const* variable{dyn_cast<VarDecl>(reference->getDecl())};
        return variable ? local_provenance(*variable) : Provenance::unproven;
    }
    if (auto const* member{dyn_cast<MemberExpr>(expression)}) {
        return isa<FieldDecl>(member->getMemberDecl()) ? value_provenance(member->getBase())
                                                       : Provenance::unproven;
    }
    if (auto const* construction{dyn_cast<CXXConstructExpr>(expression)}) {
        // An explicitly written temporary, including CTAD, introduces its own representation.
        if (isa<CXXTemporaryObjectExpr>(construction) || construction->getNumArgs() != 1) {
            return Provenance::unproven;
        }
        auto const* source{construction->getArg(0)};
        // The STL can select a templated converting constructor even for a copy of
        // precisely the same specialization (e.g. pair constructed from a mutable lvalue).
        if (!policy_.ast().hasSameUnqualifiedType(construction->getType(), source->getType())) {
            return Provenance::unproven;
        }
        return value_provenance(source);
    }
    if (auto const* init{dyn_cast<InitListExpr>(expression)}) {
        return init->getNumInits() == 1 && init->getInit(0) &&
                       policy_.ast().hasSameUnqualifiedType(init->getType(),
                                                            init->getInit(0)->getType())
                 ? value_provenance(init->getInit(0))
                 : Provenance::unproven;
    }
    if (auto const* conditional{dyn_cast<ConditionalOperator>(expression)}) {
        return value_provenance(conditional->getTrueExpr()) == Provenance::external
                 ? value_provenance(conditional->getFalseExpr())
                 : Provenance::unproven;
    }
    if (auto const* binary{dyn_cast<BinaryOperator>(expression)}) {
        return binary->getOpcode() == BO_Comma ? value_provenance(binary->getRHS())
                                               : Provenance::unproven;
    }
    if (auto const* unary{dyn_cast<UnaryOperator>(expression)}) {
        return unary->getOpcode() == UO_Deref || unary->getOpcode() == UO_AddrOf
                 ? value_provenance(unary->getSubExpr())
                 : Provenance::unproven;
    }
    auto const* call{dyn_cast<CallExpr>(expression)};
    if (!call) {
        return Provenance::unproven;
    }
    auto const* callee{call->getDirectCallee()};
    if (!callee || restricted_types::factory_mask(callee)) {
        return Provenance::unproven;
    }
    if (auto const* operation{dyn_cast<CXXOperatorCallExpr>(call)};
        operation && operation->isAssignmentOp()) {
        return operation->getNumArgs() == 2 &&
                       value_provenance(operation->getArg(0)) == Provenance::external
                 ? value_provenance(operation->getArg(1))
                 : Provenance::unproven;
    }
    auto const name{restricted_types::standard_name(callee)};
    if (restricted_types::forwards_argument(name)) {
        return call->getNumArgs() == 1 ? value_provenance(call->getArg(0)) : Provenance::unproven;
    }
    // These forward the user-supplied callable's result. Its origin cannot be inferred
    // from the fact that the invocation machinery lives in a library header.
    if (name == "invoke" || name == "invoke_r" || name == "visit" || name == "apply") {
        return Provenance::unproven;
    }
    if (!policy_.is_external(callee->getLocation())) {
        return Provenance::unproven;
    }
    // A standard container's deliberately chosen value type can reappear in its
    // accessors. By contrast, map<Key, Value>::insert imposes its own pair.
    if (auto const* member{dyn_cast<CXXMemberCallExpr>(call)}) {
        if (auto const* object{member->getImplicitObjectArgument()};
            object && (classify(object->getType()) & classify(call->getType()))) {
            return value_provenance(object);
        }
    }
    return Provenance::external;
}

void RestrictedTypes::invalidate(Expr const* target) {
    if (!target) {
        return;
    }
    target = target->IgnoreParenImpCasts();
    if (auto const* cast{dyn_cast<ExplicitCastExpr>(target)};
        cast && (cast->isGLValue() || cast->getType()->isPointerType())) {
        invalidate(cast->getSubExpr());
        return;
    }
    if (auto const* member{dyn_cast<MemberExpr>(target)}) {
        invalidate(member->getBase());
        return;
    }
    if (auto const* unary{dyn_cast<UnaryOperator>(target)};
        unary && (unary->getOpcode() == UO_Deref || unary->getOpcode() == UO_AddrOf)) {
        invalidate(unary->getSubExpr());
        return;
    }
    if (auto const* call{dyn_cast<CallExpr>(target)};
        call && (call->isGLValue() || call->getType()->isPointerType())) {
        // A reference result can alias the receiver or any of its borrowed arguments.
        if (auto const* member{dyn_cast<CXXMemberCallExpr>(call)}) {
            invalidate(member->getImplicitObjectArgument());
        }
        for (auto const* argument : call->arguments()) {
            invalidate(argument);
        }
        return;
    }
    auto const* reference{dyn_cast<DeclRefExpr>(target)};
    if (!reference) {
        return;
    }
    auto const* variable{dyn_cast<VarDecl>(reference->getDecl())};
    if (auto const* binding{dyn_cast<BindingDecl>(reference->getDecl())}) {
        variable = binding->getDecomposedDecl();
    }
    if (!variable || !variable->hasLocalStorage() || isa<ParmVarDecl>(variable) ||
        !invalidated_.insert(variable).second) {
        return;
    }
    if (variable->getType()->isReferenceType() || variable->getType()->isPointerType()) {
        invalidate(variable->getInit());
    }
}

void RestrictedTypes::finish_call_or_assignment(Stmt const& statement) {
    if (auto const* binary{dyn_cast<BinaryOperator>(&statement)};
        binary && binary->isAssignmentOp()) {
        auto const type{binary->getLHS()->getType()};
        if (!type->isScalarType() || type->isPointerType()) {
            invalidate(binary->getLHS());
            if (type->isPointerType() && !type->getPointeeType().isConstQualified()) {
                // A reassigned pointer may subsequently write to either pointee across
                // control-flow paths. Its initializer alone can no longer identify it.
                invalidate(binary->getRHS());
            }
        }
        return;
    }
    auto const* call{dyn_cast<CallExpr>(&statement)};
    if (!call) {
        return;
    }
    std::uint32_t argument_offset{};
    if (auto const* operation{dyn_cast<CXXOperatorCallExpr>(call)}) {
        if (operation->isAssignmentOp()) {
            if (operation->getNumArgs() != 2 ||
                value_provenance(operation->getArg(1)) != Provenance::external) {
                invalidate(operation->getArg(0));
            }
            return;
        }
        if (isa_and_nonnull<CXXMethodDecl>(call->getDirectCallee())) {
            argument_offset = 1;
        }
    }
    auto const* callee{call->getDirectCallee()};
    if (restricted_types::forwards_argument(restricted_types::standard_name(callee))) {
        return;
    }
    // The prototype still describes writable arguments if a function pointer prevents
    // Clang from resolving the callee declaration.
    auto type{callee ? callee->getType() : call->getCallee()->getType()};
    if (auto const pointee{type->getPointeeType()}; !pointee.isNull()) {
        type = pointee;
    }
    auto const* prototype{type->getAs<FunctionProtoType>()};
    auto const count{call->getNumArgs()};
    for (std::uint32_t index{argument_offset}; index < count; ++index) {
        auto const* argument{call->getArg(index)};
        auto const position{index - argument_offset};
        auto const parameter{prototype && position < prototype->getNumParams()
                                 ? prototype->getParamType(position)
                                 : argument->getType()};
        if (!parameter->isReferenceType() && !parameter->isPointerType()) {
            continue;
        }
        auto const pointee{parameter->getPointeeType()};
        if (!pointee.isConstQualified() && (pointee->isRecordType() || pointee->isPointerType() ||
                                            pointee->isArrayType() || pointee->isVoidType())) {
            invalidate(argument);
        }
    }
}

RestrictedTypes::ValueUse
    RestrictedTypes::child_use(Stmt const* parent, Stmt const& child, ValueUse parent_use) {
    if (auto const* expression{dyn_cast_or_null<Expr>(parent)}) {
        if (isa<ParenExpr,
                ImplicitCastExpr,
                ExprWithCleanups,
                MaterializeTemporaryExpr,
                CXXBindTemporaryExpr>(expression)) {
            return parent_use;
        }
        if (auto const* cast{dyn_cast<ExplicitCastExpr>(expression)};
            cast && cast->getType()->isVoidType()) {
            return ValueUse::discarded;
        }
        if (auto const* binary{dyn_cast<BinaryOperator>(expression)};
            binary && binary->getOpcode() == BO_Comma) {
            return binary->getRHS() == &child ? parent_use : ValueUse::discarded;
        }
        if (auto const* cond{dyn_cast<ConditionalOperator>(expression)};
            cond && cond->getCond() != &child) {
            return parent_use;
        }
        return ValueUse::consumed;
    }
    return isa_and_nonnull<ReturnStmt>(parent) ? ValueUse::consumed : ValueUse::discarded;
}

RestrictedTypes::Mask RestrictedTypes::expression_mask(Expr const& expression, ValueUse use) {
    if (auto const* id{dyn_cast<CXXTypeidExpr>(&expression)}; id && id->isTypeOperand()) {
        return classify(id->getTypeOperand(policy_.ast())) & restricted_types::double_math;
    }

    if (auto const* lambda{dyn_cast<LambdaExpr>(&expression)}) {
        return classify(lambda->getCallOperator()->getReturnType());
    }
    if (auto const* trait{dyn_cast<UnaryExprOrTypeTraitExpr>(&expression)}) {
        return trait->isArgumentType() ? classify(trait->getArgumentType()) : 0;
    }
    if (auto const* lookup{dyn_cast<UnresolvedLookupExpr>(&expression)}) {
        Mask mask{};
        if (lookup->getQualifierLoc() && lookup->getNumDecls()) {
            mask = ~Mask{};
            for (auto const* candidate : lookup->decls()) {
                mask &= restricted_types::factory_mask(candidate->getUnderlyingDecl());
            }
        }
        if (lookup->hasExplicitTemplateArgs()) {
            llvm::SmallPtrSet<Type const*, 8> visited;
            for (auto const& arg : lookup->template_arguments()) {
                mask |= inspect_argument(arg.getArgument(), visited);
            }
        }
        return mask;
    }

    Mask explicit_mask{};
    if (auto const* reference{dyn_cast<DeclRefExpr>(&expression)}) {
        explicit_mask = restricted_types::factory_mask(reference->getDecl());
        if (reference->hasExplicitTemplateArgs()) {
            llvm::SmallPtrSet<Type const*, 8> visited;
            for (auto const& arg : reference->template_arguments()) {
                explicit_mask |= inspect_argument(arg.getArgument(), visited);
            }
        }
        if (use == ValueUse::discarded || !isa<VarDecl, BindingDecl>(reference->getDecl())) {
            return explicit_mask;
        }
    } else if (auto const* member{dyn_cast<MemberExpr>(&expression)}) {
        if (use == ValueUse::discarded || !isa<FieldDecl, VarDecl>(member->getMemberDecl())) {
            return 0;
        }
    } else if (!isa<CXXNewExpr,
                    CallExpr,
                    CXXConstructExpr,
                    CXXUnresolvedConstructExpr,
                    ExplicitCastExpr,
                    InitListExpr>(expression)) {
        return 0;
    }
    auto mask{classify(expression.getType())};
    if (!mask) {
        return explicit_mask;
    }
    if (auto const* construction{dyn_cast<CXXConstructExpr>(&expression)}) {
        // An argument implicitly converted to the callee's representation is not
        // an authored construction. Its spelled operand is visited independently.
        if (construction->IgnoreUnlessSpelledInSource() != construction) {
            return explicit_mask;
        }
        // Omitted aggregate fields have implicit construction located at the closing brace.
        Token token;
        if (!Lexer::getRawToken(construction->getBeginLoc(),
                                token,
                                policy_.ast().getSourceManager(),
                                policy_.ast().getLangOpts()) &&
            token.is(tok::r_brace)) {
            return explicit_mask;
        }
    }
    if (mask & ~restricted_types::union_type) {
        llvm::TimeTraceScope trace{"IOJ restricted value provenance"};
        llvm::SmallVector<VarDecl const*, 4> dependencies;
        auto const deferred_mask{mask & ~(restricted_types::union_type | frames_.back().owned |
                                          frames_.back().deferred)};
        auto const record_read{!loops_.empty() && deferred_mask &&
                               isa<DeclRefExpr, MemberExpr>(expression)};
        llvm::SmallVectorImpl<VarDecl const*>* collector{record_read ? &dependencies : nullptr};
        llvm::SaveAndRestore recording{read_dependencies_, collector};
        if (value_provenance(&expression) == Provenance::external) {
            if (!dependencies.empty()) {
                defer_loop_reads(expression, deferred_mask, dependencies);
            }
            mask &= restricted_types::union_type;
        }
    }
    return mask | explicit_mask;
}

void RestrictedTypes::defer_loop_reads(Expr const& expression,
                                       Mask mask,
                                       llvm::ArrayRef<VarDecl const*> dependencies) {
    // A write later in the body can reach this read on the next iteration. Record only
    // proven restricted reads of storage that survives this loop's backedge.
    for (auto& loop : loops_) {
        if (loop.initializer) {
            continue;
        }
        for (auto const* variable : dependencies) {
            if (!loop.iteration_locals.contains(variable)) {
                loop.reads.push_back({variable, expression.getExprLoc(), mask});
            }
        }
    }
    frames_.back().deferred |= mask;
}

void RestrictedTypes::diagnose(SourceLocation location, Mask mask) {
    for (auto const& entry : restricted_types::restrictions) {
        if (mask & entry.kind) {
            policy_.report(location, entry.rule);
        }
    }
}

void RestrictedTypes::enter(Decl const& declaration) {
    auto frame{frames_.back()};
    frame.statement = nullptr;
    frame.use = isa<VarDecl, FieldDecl>(declaration) ? ValueUse::consumed : ValueUse::discarded;
    if (isa<FunctionDecl, RecordDecl>(declaration)) {
        frame.owned = 0;
        frame.deferred = 0;
        frame.return_type = 0;
    }
    auto& current{frames_.emplace_back(frame)};
    if (declaration.isImplicit() || !policy_.is_first_party(declaration.getBeginLoc())) {
        return;
    }

    Mask mask{};
    if (auto const* function{dyn_cast<FunctionDecl>(&declaration)}) {
        if (auto const* method{dyn_cast<CXXMethodDecl>(function)};
            method && method->getParent()->isLambda()) {
            return;
        }
        mask = classify(function->getReturnType());
        current.return_type = mask;
    } else if (auto const* variable{dyn_cast<VarDecl>(&declaration)}) {
        if (!loops_.empty() && deduced_local(*variable)) {
            for (auto& loop : loops_) {
                if (!loop.initializer) {
                    loop.iteration_locals.insert(variable);
                }
            }
        }
        mask = classify(variable->getType());
        if (auto const* parameter{dyn_cast<ParmVarDecl>(variable)}) {
            // A parameter nested in a function-pointer type belongs to the owning declaration.
            // The function's own parameters remain independently reviewable.
            auto const* function{dyn_cast<FunctionDecl>(parameter->getDeclContext())};
            if (!function || !llvm::is_contained(function->parameters(), parameter)) {
                mask &= ~frame.return_type;
            } else {
                current.owned = 0;
                if (auto const* pattern{function->getTemplateInstantiationPattern(false)};
                    pattern && parameter->getFunctionScopeIndex() < pattern->getNumParams()) {
                    auto const pattern_type{
                        pattern->getParamDecl(parameter->getFunctionScopeIndex())->getType()};
                    if (pattern_type->isDependentType()) {
                        mask &= classify(pattern_type);
                    }
                }
            }
        }
        if (mask && deduced_local(*variable)) {
            llvm::TimeTraceScope trace{"IOJ restricted value provenance"};
            if (local_provenance(*variable) == Provenance::external) {
                mask &= restricted_types::union_type;
            }
        }
    } else if (auto const* field{dyn_cast<FieldDecl>(&declaration)}) {
        mask = classify(field->getType());
    } else if (auto const* alias{dyn_cast<TypedefNameDecl>(&declaration)}) {
        mask = classify(alias->getUnderlyingType());
    } else if (auto const* record{dyn_cast<CXXRecordDecl>(&declaration)};
               record && record->isThisDeclarationADefinition()) {
        for (auto const& base : record->bases()) {
            diagnose(base.getBeginLoc(), classify(base.getType()) & restricted_types::double_math);
        }
    }

    if (auto const report_mask{mask & ~current.owned}) {
        auto const start{declaration.getBeginLoc()};
        diagnose(start.isMacroID() ? start : declaration.getLocation(), report_mask);
    }
    if (!isa<FunctionDecl>(declaration)) {
        current.owned |= mask;
    }
}

void RestrictedTypes::enter(Stmt const& statement) {
    auto frame{frames_.back()};
    auto const* parent{frame.statement};
    if (!loops_.empty() && parent == loops_.back().statement) {
        if (auto const* loop{dyn_cast<ForStmt>(parent)}; loop && loop->getInit() == &statement) {
            loops_.back().initializer = &statement;
        } else if (auto const* range{dyn_cast<CXXForRangeStmt>(parent)};
                   range &&
                   (range->getInit() == &statement || range->getRangeInit() == &statement)) {
            loops_.back().initializer = &statement;
        }
    }
    if (isa<ForStmt, CXXForRangeStmt, WhileStmt, DoStmt>(statement)) {
        loops_.emplace_back(statement);
    }
    if (parent) {
        frame.use = child_use(parent, statement, frame.use);
    }
    frame.statement = &statement;
    if (auto const* lambda{dyn_cast_or_null<LambdaExpr>(parent)};
        lambda && lambda->getBody() == &statement) {
        frame.owned = 0;
        frame.deferred = 0;
        frame.return_type = classify(lambda->getCallOperator()->getReturnType());
    }
    if (isa<ReturnStmt>(statement)) {
        frame.owned |= frame.return_type;
    }
    auto& current{frames_.emplace_back(frame)};
    auto const* expression{dyn_cast<Expr>(&statement)};
    if (!expression || !policy_.is_first_party(expression->getBeginLoc())) {
        return;
    }
    auto const mask{expression_mask(*expression, current.use)};
    auto const report_mask{mask & ~current.owned};
    if (report_mask || (mask && isa<LambdaExpr>(expression))) {
        // A lambda's return type introduces an interface independently of the surrounding
        // initializer.
        diagnose(isa<LambdaExpr>(expression) ? expression->getBeginLoc() : expression->getExprLoc(),
                 isa<LambdaExpr>(expression) ? mask : report_mask);
    }
    current.owned |= mask;
}

void RestrictedTypes::leave() {
    if (auto const* statement{frames_.back().statement}) {
        finish_call_or_assignment(*statement);
        if (!loops_.empty()) {
            auto& loop{loops_.back()};
            if (loop.statement == statement) {
                for (auto const& read : loop.reads) {
                    if (invalidated_.contains(read.storage)) {
                        diagnose(read.location, read.mask);
                    }
                }
                loops_.pop_back();
            } else if (loop.initializer == statement) {
                loop.initializer = nullptr;
            }
        }
    }
    frames_.pop_back();
}

} // namespace clang::ioj
