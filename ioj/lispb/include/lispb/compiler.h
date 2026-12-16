#pragma once
#include <lispb/compiled_target.h>
#include <lispb/cpp/cpp_ir.h>
#include <lispb/cpp/cpp_types.h>
#include <lispb/diagnostics.h>
#include <lispb/project_module_id.h>
#include <lispb/schema/declarations/declarations.h>
#include <lispb/schema/declarations/manifest.h>
#include <lispb/schema/declarations/registered_types.h>
#include <lispb/schema/type_graph.h>
#include <lispb/strings.h>
#include <lispb/syntax/sources.h>
#include <lispb/syntax/syntax.h>
#include <lispb/syntax/tokens.h>

#include <filesystem>
#include <string>
#include <vector>

namespace lispb {
class Project;

class Compiler {
  public:
    Compiler();
    Compiler(Compiler const&) = delete;
    Compiler(Compiler&&) = delete;
    auto operator=(Compiler const&) -> Compiler& = delete;
    auto operator=(Compiler&&) -> Compiler& = delete;

    auto strings() -> Strings& { return strings_; }
    auto strings() const -> Strings const& { return strings_; }
    auto diagnostics() const -> Diagnostics const& { return diagnostics_; }
    auto declarations() -> Declarations& { return declarations_; }
    auto declarations() const -> Declarations const& { return declarations_; }
    auto sources() -> Sources& { return sources_; }
    auto tokens() -> Tokens& { return tokens_; }
    auto syntax() -> Syntax& { return syntax_; }
    auto cpp_types() -> cpp::CppTypes& { return cpp_types_; }
    auto registered_types() -> RegisteredTypes& { return registered_types_; }
    auto ir() -> cpp::CppIR& { return ir_; }
    auto types() const -> schema::TypeGraph const& { return types_; }

    auto compile(Project const& project, ProjectModuleId target) -> CompiledTarget&;
    auto analyze(Project const& project, ProjectModuleId target) -> CompiledTarget&;
    void lower();
    auto generate() -> CompiledTarget&;
  private:
    // Retain loaded sources and overlays for the next compilation.
    void reset_compilation();

    enum class Stage : std::uint8_t { empty, analyzed, lowered };

    struct LoweredFile {
        std::size_t index;
        std::size_t declaration;
    };

    Strings strings_;
    Diagnostics diagnostics_{strings_};
    Declarations declarations_{strings_};
    Sources sources_{strings_, diagnostics_};
    Tokens tokens_;
    Syntax syntax_{sources_, tokens_};
    cpp::CppTypes cpp_types_{strings_};
    RegisteredTypes registered_types_{cpp_types_, declarations_};
    cpp::CppIR ir_{strings_, cpp_types_};

    Stage stage_{Stage::empty};
    std::vector<std::string> module_owners_;
    std::vector<LoweredFile> lowered_;
    std::vector<lispb::cpp::CppFileId> files_;
    std::vector<schema::TypeId> documentation_records_;
    std::filesystem::path documentation_path_;

    lispb::Manifest manifest_;
    schema::TypeGraph types_;
    CompiledTarget output_;
};

} // namespace lispb
