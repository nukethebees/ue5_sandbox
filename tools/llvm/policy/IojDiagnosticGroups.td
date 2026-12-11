def IojPair : DiagGroup<"ioj-pair">;
def IojTuple : DiagGroup<"ioj-tuple">;
def IojVariant : DiagGroup<"ioj-variant">;
def IojDeque : DiagGroup<"ioj-deque">;
def IojList : DiagGroup<"ioj-list">;
def IojForwardList : DiagGroup<"ioj-forward-list">;
def IojSharedPtr : DiagGroup<"ioj-shared-ptr">;
def IojWeakPtr : DiagGroup<"ioj-weak-ptr">;
def IojFunction : DiagGroup<"ioj-function">;
def IojMoveOnlyFunction : DiagGroup<"ioj-move-only-function">;
def IojAny : DiagGroup<"ioj-any">;
def IojMultimap : DiagGroup<"ioj-multimap">;
def IojMultiset : DiagGroup<"ioj-multiset">;
def IojFuture : DiagGroup<"ioj-future">;
def IojPromise : DiagGroup<"ioj-promise">;
def IojPackagedTask : DiagGroup<"ioj-packaged-task">;
def IojRegex : DiagGroup<"ioj-regex">;
def IojUnion : DiagGroup<"ioj-union">;
def IojBoolMember : DiagGroup<"ioj-bool-member">;
def IojOptionalMember : DiagGroup<"ioj-optional-member">;
def IojVirtual : DiagGroup<"ioj-virtual">;
def IojUnionDeclaration : DiagGroup<"ioj-union-declaration">;
def IojUnionAccess : DiagGroup<"ioj-union-access">;
def IojExceptions : DiagGroup<"ioj-exceptions">;
def IojRestrictedFunction : DiagGroup<"ioj-restricted-function">;
def IojLoopConditionCall : DiagGroup<"ioj-loop-condition-call">;
def IojLoopViewAccessorCall : DiagGroup<"ioj-loop-view-accessor-call">;
def IojLoopViewConstruction : DiagGroup<"ioj-loop-view-construction">;

def IojIostream : DiagGroup<"ioj-iostream">;
def IojCerr : DiagGroup<"ioj-cerr">;
def IojCout : DiagGroup<"ioj-cout">;

def IojVector2d : DiagGroup<"ioj-vector2d">;
def IojVector3d : DiagGroup<"ioj-vector3d">;
def IojVector4d : DiagGroup<"ioj-vector4d">;
def IojQuaternion4d : DiagGroup<"ioj-quaternion4d">;
def IojTransform3d : DiagGroup<"ioj-transform3d">;

def IojArchitecture : DiagGroup<"ioj-architecture", [
    IojPair, IojTuple, IojVariant, IojDeque, IojList, IojForwardList,
    IojSharedPtr, IojWeakPtr, IojFunction, IojMoveOnlyFunction, IojAny,
    IojMultimap, IojMultiset, IojFuture, IojPromise, IojPackagedTask, IojRegex,
    IojUnion, IojBoolMember, IojOptionalMember, IojVirtual, IojUnionDeclaration,
    IojUnionAccess, IojExceptions, IojRestrictedFunction, IojIostream, IojCerr, IojCout,
    IojVector2d, IojVector3d, IojVector4d, IojQuaternion4d, IojTransform3d]>;
def IojSimulation : DiagGroup<"ioj-simulation", [
    IojLoopConditionCall, IojLoopViewAccessorCall, IojLoopViewConstruction]>;
def IojSnakeCase : DiagGroup<"ioj-snake-case">;
def IojPascalCase : DiagGroup<"ioj-pascal-case">;
def IojBoolPrefix : DiagGroup<"ioj-bool-prefix">;
def IojFieldSuffix : DiagGroup<"ioj-field-suffix">;
def IojNaming : DiagGroup<"ioj-naming", [
    IojSnakeCase, IojPascalCase, IojBoolPrefix, IojFieldSuffix]>;
def IojPolicy : DiagGroup<"ioj-policy", [IojArchitecture, IojSimulation, IojNaming]>;
