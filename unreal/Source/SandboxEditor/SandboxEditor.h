#pragma once

#include "Modules/ModuleInterface.h"

class SANDBOXEDITOR_API FSandboxEditorModule : public IModuleInterface {
  public:
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;

  private:
    void register_menu_extensions();
};
