#pragma once

#include <clang/Basic/SourceLocation.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/StringMap.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace llvm::json {
class Array;
}

namespace clang {
class NamedDecl;
class Preprocessor;
}

namespace clang::ioj {

using RestrictionMask = std::uint64_t;

struct RestrictedInclude {
    SourceLocation location;
    unsigned index;
};

struct QualifiedName {
    std::string spelling;
    std::vector<std::string> namespaces;
};

struct SpecialisedTypes {
    RestrictionMask double_math() const {
        return vector2d | vector3d | vector4d | quaternion4d | transform3d;
    }

    RestrictionMask regex{};
    RestrictionMask vector2d{};
    RestrictionMask vector3d{};
    RestrictionMask vector4d{};
    RestrictionMask quaternion4d{};
    RestrictionMask transform3d{};
};

class PolicyRestrictions {
  public:
    static constexpr unsigned max_types{63};
    static constexpr RestrictionMask union_type{RestrictionMask{1} << max_types};

    static llvm::Expected<PolicyRestrictions>
        load(llvm::StringRef path, llvm::StringRef expected_sha256, Preprocessor const& pp);

    RestrictionMask type_mask(NamedDecl const* declaration) const;
    RestrictionMask factory_mask(NamedDecl const* declaration) const;
    std::optional<unsigned> function_index(NamedDecl const& declaration) const;
    std::optional<unsigned> variable_index(NamedDecl const& declaration) const;
    std::optional<unsigned> include_index(llvm::StringRef filename) const;

    SpecialisedTypes const& specialised() const { return specialised_; }
    llvm::StringRef type_name(unsigned index) const { return types_.names[index].spelling; }
    llvm::StringRef function_name(unsigned index) const { return functions_.names[index].spelling; }
    llvm::StringRef variable_name(unsigned index) const { return variables_.names[index].spelling; }
    llvm::StringRef include_name(unsigned index) const { return includes_[index]; }

  private:
    enum class Category { type, function, variable };

    struct NameIndex {
        llvm::Error add(llvm::StringRef name,
                        Category category,
                        Preprocessor const& pp,
                        llvm::StringRef field);
        std::optional<unsigned> find(NamedDecl const& declaration) const;

        std::vector<QualifiedName> names;
        llvm::StringMap<llvm::SmallVector<unsigned, 1>> candidates;
    };

    llvm::Error read_types(llvm::json::Array const& types, Preprocessor const& pp);

    NameIndex types_;
    NameIndex factories_;
    NameIndex functions_;
    NameIndex variables_;
    std::vector<RestrictionMask> factory_masks_;
    SpecialisedTypes specialised_;
    std::vector<std::string> includes_;
    llvm::StringMap<unsigned> include_indexes_;
};

} // namespace clang::ioj
