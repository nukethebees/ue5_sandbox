#pragma once

#include <clang/Basic/DiagnosticIDs.h>
#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/DenseSet.h>

#include <cstdint>
#include <string>
#include <vector>

namespace clang {
class ASTContext;
class FileEntry;
class SourceManager;
} // namespace clang

namespace clang::ioj {

struct PolicyOptions {
    std::string native_root;
    std::vector<std::string> generated_roots;
};

enum class TranslationUnitKind : std::uint8_t { ordinary, cmake_unity };
enum class SourceOrigin : std::uint8_t { unknown, first_party, third_party, system };
enum class Subsystem : std::uint8_t { ordinary, simulation, layout, lispb };
enum class SourceForm : std::uint8_t { authored, generated };
enum class TestScope : std::uint8_t { production, test, lispb_tests };
enum class SourceRole : std::uint8_t { header, implementation };

struct SourceOwnership {
    bool is_first_party() const { return origin == SourceOrigin::first_party; }
    bool is_external() const {
        return origin == SourceOrigin::third_party || origin == SourceOrigin::system;
    }
    bool is_simulation() const { return subsystem == Subsystem::simulation; }
    bool is_layout() const { return subsystem == Subsystem::layout; }
    bool is_lispb() const { return subsystem == Subsystem::lispb; }
    bool is_generated() const { return form == SourceForm::generated; }
    bool is_test() const { return test_scope != TestScope::production; }
    bool is_lispb_tests() const { return test_scope == TestScope::lispb_tests; }
    bool is_implementation() const { return role == SourceRole::implementation; }

    SourceOrigin origin{SourceOrigin::unknown};
    Subsystem subsystem{Subsystem::ordinary};
    SourceForm form{SourceForm::authored};
    TestScope test_scope{TestScope::production};
    SourceRole role{SourceRole::header};
};

class PolicyContext {
  public:
    PolicyContext(ASTContext& context, PolicyOptions const& options);

    ASTContext& ast() const { return context_; }

    // Source ownership follows the responsible spelling. Pass an expansion location for rules
    // defined at the invocation site. The effective translation unit unwraps CMake unity builds.
    SourceOwnership ownership(SourceLocation location);
    SourceOwnership translation_unit(SourceLocation location);
    bool is_first_party(SourceLocation location) { return ownership(location).is_first_party(); }
    bool is_external(SourceLocation location) { return ownership(location).is_external(); }
    void report(SourceLocation location, diag::kind rule);

  private:
    SourceOwnership classify(FileID file) const;
    SourceOwnership file_ownership(FileID file);
    FileID unit_for_file(FileID file);

    ASTContext& context_;
    SourceManager& sources_;
    std::string native_root_;
    std::vector<std::string> generated_roots_;
    TranslationUnitKind translation_unit_kind_{TranslationUnitKind::ordinary};
    llvm::DenseMap<FileID, SourceOwnership> ownership_;
    llvm::DenseMap<FileID, FileID> units_;
    llvm::DenseMap<diag::kind,
                   llvm::DenseMap<FileEntry const*, llvm::DenseSet<SourceLocation::UIntTy>>>
        emitted_;
};

} // namespace clang::ioj
