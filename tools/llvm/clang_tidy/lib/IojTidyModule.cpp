#include "ForbiddenStdType.hpp"
#include "LoopConditionCallCheck.hpp"
#include "LoopViewAccessorCallCheck.hpp"
#include "LoopViewConstructionCheck.hpp"
#include "NoPairCheck.hpp"
#include "NoTupleCheck.hpp"

#include <clang-tidy/ClangTidyModule.h>

#include <algorithm>
#include <string>

namespace clang::tidy::ioj {

class RestrictedTypeCheck : public ClangTidyCheck {
  public:
    RestrictedTypeCheck(StringRef name, ClangTidyContext* context)
        : ClangTidyCheck{name, context}
        , type_{name.drop_front(StringRef{"ioj-no-"}.size()).str()} {
        std::replace(type_.begin(), type_.end(), '-', '_');
    }
    void registerMatchers(ast_matchers::MatchFinder* finder) override {
        register_forbidden_std_type_matchers(*finder, *this);
    }
    void check(ast_matchers::MatchFinder::MatchResult const& result) override {
        auto const location{forbidden_std_type_location(result, type_)};
        if (location.isValid()) {
            diag(location, "%0 requires explicit approval")
                << (type_ == "union" ? "union" : "std::" + type_);
        }
    }

  private:
    std::string type_;
};

class IojTidyModule : public ClangTidyModule {
  public:
    void addCheckFactories(ClangTidyCheckFactories& factories) override {
        factories.registerCheck<LoopConditionCallCheck>("ioj-loop-condition-call");
        factories.registerCheck<LoopViewConstructionCheck>("ioj-loop-view-construction");
        factories.registerCheck<LoopViewAccessorCallCheck>("ioj-loop-view-accessor-call");
        factories.registerCheck<NoPairCheck>("ioj-no-pair");
        factories.registerCheck<NoTupleCheck>("ioj-no-tuple");
        for (auto name : {"ioj-no-variant",
                          "ioj-no-deque",
                          "ioj-no-list",
                          "ioj-no-forward-list",
                          "ioj-no-shared-ptr",
                          "ioj-no-weak-ptr",
                          "ioj-no-function",
                          "ioj-no-move-only-function",
                          "ioj-no-any",
                          "ioj-no-multimap",
                          "ioj-no-multiset",
                          "ioj-no-future",
                          "ioj-no-promise",
                          "ioj-no-packaged-task",
                          "ioj-no-regex",
                          "ioj-no-union"}) {
            factories.registerCheck<RestrictedTypeCheck>(name);
        }
    }
};

static ClangTidyModuleRegistry::Add<IojTidyModule> registration{"ioj-module",
                                                                "Project-specific native checks."};

} // namespace clang::tidy::ioj
