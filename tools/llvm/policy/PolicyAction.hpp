#pragma once

#include "PolicyContext.hpp"

#include <clang/Frontend/FrontendAction.h>
#include <llvm/ADT/StringRef.h>

#include <memory>
#include <string>
#include <vector>

namespace clang::ioj {

class PolicyAction final : public PluginASTAction {
  public:
    // Clang selects and configures the frontend action through these three callbacks.
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wioj-virtual"
#endif
    ActionType getActionType() override { return CmdlineBeforeMainAction; }
    bool ParseArgs(CompilerInstance const& compiler,
                   std::vector<std::string> const& arguments) override;
    std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance& compiler,
                                                   llvm::StringRef file) override;
#ifdef IOJ_NATIVE_POLICY_ACTIVE
#pragma clang diagnostic pop
#endif

  private:
    PolicyOptions options_;
};

}
