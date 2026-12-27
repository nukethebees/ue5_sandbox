include "Diagnostic.td"
include "IojDiagnosticGroups.td"

let Component = "Frontend" in {

class IojWarning<DiagGroup group, string text> : Warning<text>, InGroup<group>, DefaultIgnore;

def warn_ioj_restricted_types : IojWarning<IojRestrictedTypes,
    "use of type '%0' requires explicit approval">;
def warn_ioj_restricted_functions : IojWarning<IojRestrictedFunctions,
    "use of function '%0' requires explicit approval">;
def warn_ioj_restricted_variables : IojWarning<IojRestrictedVariables,
    "use of variable '%0' requires explicit approval">;
def warn_ioj_restricted_includes : IojWarning<IojRestrictedIncludes,
    "including <%0> requires explicit approval">;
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

}
