include "Diagnostic.td"
include "IojDiagnosticGroups.td"

let Component = "Frontend" in {

class IojWarning<DiagGroup group, string text> : Warning<text>, InGroup<group>, DefaultIgnore;

def warn_ioj_pair : IojWarning<IojPair,
    "std::pair requires explicit approval; use a named aggregate">;
def warn_ioj_tuple : IojWarning<IojTuple,
    "std::tuple requires explicit approval; use a named aggregate">;
def warn_ioj_variant : IojWarning<IojVariant,
    "std::variant requires explicit approval">;
def warn_ioj_deque : IojWarning<IojDeque,
    "std::deque requires explicit approval">;
def warn_ioj_list : IojWarning<IojList,
    "std::list requires explicit approval">;
def warn_ioj_forward_list : IojWarning<IojForwardList,
    "std::forward_list requires explicit approval">;
def warn_ioj_shared_ptr : IojWarning<IojSharedPtr,
    "std::shared_ptr requires explicit approval">;
def warn_ioj_weak_ptr : IojWarning<IojWeakPtr,
    "std::weak_ptr requires explicit approval">;
def warn_ioj_function : IojWarning<IojFunction,
    "std::function requires explicit approval">;
def warn_ioj_move_only_function : IojWarning<IojMoveOnlyFunction,
    "std::move_only_function requires explicit approval">;
def warn_ioj_any : IojWarning<IojAny,
    "std::any requires explicit approval">;
def warn_ioj_multimap : IojWarning<IojMultimap,
    "std::multimap requires explicit approval">;
def warn_ioj_multiset : IojWarning<IojMultiset,
    "std::multiset requires explicit approval">;
def warn_ioj_future : IojWarning<IojFuture,
    "std::future requires explicit approval">;
def warn_ioj_promise : IojWarning<IojPromise,
    "std::promise requires explicit approval">;
def warn_ioj_packaged_task : IojWarning<IojPackagedTask,
    "std::packaged_task requires explicit approval">;
def warn_ioj_regex : IojWarning<IojRegex,
    "std::regex requires explicit approval">;
def warn_ioj_union : IojWarning<IojUnion,
    "union requires explicit approval">;
def warn_ioj_bool_member : IojWarning<IojBoolMember,
    "bool data members require explicit approval">;
def warn_ioj_optional_member : IojWarning<IojOptionalMember,
    "std::optional data members require explicit approval">;
def warn_ioj_virtual : IojWarning<IojVirtual,
    "virtual functions require explicit approval">;
def warn_ioj_union_declaration : IojWarning<IojUnionDeclaration,
    "unions require explicit approval">;
def warn_ioj_union_access : IojWarning<IojUnionAccess,
    "union member access requires explicit approval">;
def warn_ioj_exceptions : IojWarning<IojExceptions,
    "exception handling requires explicit approval">;
def warn_ioj_restricted_function : IojWarning<IojRestrictedFunction,
    "use of this standard library function requires explicit approval">;
def warn_ioj_iostream : IojWarning<IojIostream,
    "including <iostream> requires explicit approval">;
def warn_ioj_cerr : IojWarning<IojCerr,
    "use of std::cerr requires explicit approval">;
def warn_ioj_cout : IojWarning<IojCout,
    "use of std::cout requires explicit approval">;
def warn_ioj_loop_condition_call : IojWarning<IojLoopConditionCall,
    "function calls do not belong in C-style for-loop conditions">;
def warn_ioj_loop_view_accessor_call : IojWarning<IojLoopViewAccessorCall,
    "view accessor is called inside a loop; resolve the view before entering the loop">;
def warn_ioj_loop_view_construction : IojWarning<IojLoopViewConstruction,
    "view is constructed inside a loop; resolve the view before entering the loop">;

def warn_ioj_snake_case : IojWarning<IojSnakeCase,
    "use snake_case for this name">;
def warn_ioj_pascal_case : IojWarning<IojPascalCase,
    "use PascalCase for this type name">;
def warn_ioj_bool_prefix : IojWarning<IojBoolPrefix,
    "boolean names must not start with 'b_'">;
def warn_ioj_field_suffix : IojWarning<IojFieldSuffix,
    "private and protected fields must end with an underscore">;

def warn_ioj_vector2d : IojWarning<IojVector2d,
    "use Vector2f in place of ioj::Vector2d in native C++">;
def warn_ioj_vector3d : IojWarning<IojVector3d,
    "use Vector3f in place of ioj::Vector3d in native C++">;
def warn_ioj_vector4d : IojWarning<IojVector4d,
    "use Vector<float, 4> in place of ioj::Vector4d in native C++">;
def warn_ioj_quaternion4d : IojWarning<IojQuaternion4d,
    "use Quaternion4f in place of ioj::Quaternion4d in native C++">;
def warn_ioj_transform3d : IojWarning<IojTransform3d,
    "use RigidTransform3f in place of ioj::Transform3d in native C++">;

}
