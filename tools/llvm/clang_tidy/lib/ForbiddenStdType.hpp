#pragma once

#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <llvm/ADT/StringRef.h>

namespace clang::tidy::ioj {

void register_forbidden_std_type_matchers(ast_matchers::MatchFinder& finder,
                                          ast_matchers::MatchFinder::MatchCallback& callback);
SourceLocation forbidden_std_type_location(ast_matchers::MatchFinder::MatchResult const& result,
                                           llvm::StringRef forbidden);

} // namespace clang::tidy::ioj
