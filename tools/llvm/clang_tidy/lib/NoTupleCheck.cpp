#include "NoTupleCheck.hpp"

#include "ForbiddenStdType.hpp"

namespace clang::tidy::ioj {

void NoTupleCheck::registerMatchers(ast_matchers::MatchFinder* finder) {
    register_forbidden_std_type_matchers(*finder, *this);
}
void NoTupleCheck::check(ast_matchers::MatchFinder::MatchResult const& result) {
    auto const location{forbidden_std_type_location(result, "tuple")};
    if (location.isValid()) {
        diag(location, "std::tuple requires explicit approval; use a named aggregate");
    }
}

} // namespace clang::tidy::ioj
