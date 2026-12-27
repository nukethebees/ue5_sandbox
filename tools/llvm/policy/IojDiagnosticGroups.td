def IojRestrictedTypes : DiagGroup<"ioj-restricted-types">;
def IojRestrictedFunctions : DiagGroup<"ioj-restricted-functions">;
def IojRestrictedVariables : DiagGroup<"ioj-restricted-variables">;
def IojRestrictedIncludes : DiagGroup<"ioj-restricted-includes">;
def IojUnion : DiagGroup<"ioj-union">;
def IojBoolMember : DiagGroup<"ioj-bool-member">;
def IojOptionalMember : DiagGroup<"ioj-optional-member">;
def IojVirtual : DiagGroup<"ioj-virtual">;
def IojUnionDeclaration : DiagGroup<"ioj-union-declaration">;
def IojUnionAccess : DiagGroup<"ioj-union-access">;
def IojExceptions : DiagGroup<"ioj-exceptions">;
def IojLoopConditionCall : DiagGroup<"ioj-loop-condition-call">;
def IojLoopViewAccessorCall : DiagGroup<"ioj-loop-view-accessor-call">;
def IojLoopViewConstruction : DiagGroup<"ioj-loop-view-construction">;

def IojArchitecture : DiagGroup<"ioj-architecture", [
    IojRestrictedTypes, IojRestrictedFunctions, IojRestrictedVariables, IojRestrictedIncludes,
    IojUnion, IojBoolMember, IojOptionalMember, IojVirtual, IojUnionDeclaration,
    IojUnionAccess, IojExceptions]>;
def IojSimulation : DiagGroup<"ioj-simulation", [
    IojLoopConditionCall, IojLoopViewAccessorCall, IojLoopViewConstruction]>;
def IojSnakeCase : DiagGroup<"ioj-snake-case">;
def IojPascalCase : DiagGroup<"ioj-pascal-case">;
def IojBoolPrefix : DiagGroup<"ioj-bool-prefix">;
def IojFieldSuffix : DiagGroup<"ioj-field-suffix">;
def IojNaming : DiagGroup<"ioj-naming", [
    IojSnakeCase, IojPascalCase, IojBoolPrefix, IojFieldSuffix]>;
def IojPolicy : DiagGroup<"ioj-policy", [IojArchitecture, IojSimulation, IojNaming]>;
