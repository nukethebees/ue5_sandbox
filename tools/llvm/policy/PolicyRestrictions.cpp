#include "PolicyRestrictions.hpp"

#include <clang/AST/Decl.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/Basic/CharInfo.h>
#include <clang/Basic/IdentifierTable.h>
#include <clang/Basic/TokenKinds.h>
#include <clang/Lex/Lexer.h>
#include <clang/Lex/Preprocessor.h>
#include <clang/Lex/Token.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/STLFunctionalExtras.h>
#include <llvm/ADT/StringExtras.h>
#include <llvm/ADT/StringSet.h>
#include <llvm/ADT/Twine.h>
#include <llvm/Support/Casting.h>
#include <llvm/Support/JSON.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/SHA256.h>

#include <cstddef>
#include <utility>

namespace clang::ioj {

// llvm::json has already checked the syntax, but keeps only the last value of a key.
// Look at string tokens followed by ':' and let LLVM decode the key escapes.
static llvm::Error check_duplicate_keys(llvm::StringRef text) {
    llvm::SmallVector<llvm::StringSet<>, 2> objects;
    auto const size{text.size()};
    for (std::size_t i{}; i < size; ++i) {
        if (text[i] == '{') {
            objects.emplace_back();
        } else if (text[i] == '}') {
            objects.pop_back();
        } else if (text[i] == '"') {
            auto const start{i};
            while (text[++i] != '"') {
                if (text[i] == '\\') {
                    ++i;
                }
            }
            if (!text.drop_front(i + 1).ltrim().starts_with(":")) {
                continue;
            }

            auto key{llvm::json::parse(text.slice(start, i + 1))};
            if (!key) {
                return key.takeError();
            }
            auto const name{*key->getAsString()};
            if (!objects.back().insert(name).second) {
                return llvm::createStringError("duplicate key '" + name + "' at byte " +
                                               llvm::Twine(start));
            }
        }
    }
    return llvm::Error::success();
}

static bool valid_identifier(llvm::StringRef name, Preprocessor const& pp) {
    if (!isValidAsciiIdentifier(name)) {
        if (name.empty() || name.contains('$') || name.contains('\\')) {
            return false;
        }
        // Use Clang's language-specific Unicode identifier rules.
        auto const buffer{name.str()};
        Lexer lexer{SourceLocation{},
                    pp.getLangOpts(),
                    buffer.data(),
                    buffer.data(),
                    buffer.data() + buffer.size()};
        Token token;
        if (!lexer.LexFromRawLexer(token) || !token.is(tok::raw_identifier) ||
            token.getLength() != buffer.size()) {
            return false;
        }
    }
    auto const* identifier{pp.getIdentifierInfo(name)};
    return !identifier->isKeyword(pp.getLangOpts()) && !identifier->isCPlusPlusOperatorKeyword();
}

llvm::Error PolicyRestrictions::NameIndex::add(llvm::StringRef name,
                                               Category category,
                                               Preprocessor const& pp,
                                               llvm::StringRef field) {
    llvm::SmallVector<llvm::StringRef, 4> parts;
    name.split(parts, "::");
    bool const global{category == Category::function && parts.size() == 2 && parts.front().empty()};
    if (global) {
        parts.erase(parts.begin());
    }
    if ((!global && parts.size() < 2) ||
        !llvm::all_of(parts, [&](auto part) { return valid_identifier(part, pp); })) {
        return llvm::createStringError(field + ": invalid qualified name '" + name + "'");
    }

    auto& indexes{candidates[parts.pop_back_val()]};
    for (auto index : indexes) {
        if (names[index].spelling == name) {
            return llvm::createStringError(field + ": duplicate restriction '" + name + "'");
        }
    }

    QualifiedName entry{name.str(), {}};
    for (auto part : parts) {
        entry.namespaces.push_back(part.str());
    }
    indexes.push_back(static_cast<unsigned>(names.size()));
    names.push_back(std::move(entry));
    return llvm::Error::success();
}

static bool matches_namespace(QualifiedName const& name, NamedDecl const& declaration) {
    auto const* scope{declaration.getDeclContext()->getRedeclContext()};
    if (name.namespaces.empty()) {
        auto const* function{dyn_cast<FunctionDecl>(&declaration)};
        return scope->isTranslationUnit() && function && function->isExternC();
    }

    for (auto remaining{name.namespaces.size()}; remaining > 0; --remaining) {
        auto const& component{name.namespaces[remaining - 1]};
        if (remaining == 1 && component == "std") {
            return scope->isStdNamespace();
        }
        auto const* owner{dyn_cast<NamespaceDecl>(scope)};
        if (!owner || owner->getName() != component) {
            return false;
        }
        scope = owner->getParent()->getRedeclContext();
    }
    return scope->isTranslationUnit();
}

std::optional<unsigned> PolicyRestrictions::NameIndex::find(NamedDecl const& declaration) const {
    if (!declaration.getIdentifier()) {
        return std::nullopt;
    }
    auto const found{candidates.find(declaration.getName())};
    if (found == candidates.end()) {
        return std::nullopt;
    }
    for (auto index : found->second) {
        if (matches_namespace(names[index], declaration)) {
            return index;
        }
    }
    return std::nullopt;
}

static llvm::Error
    read_strings(llvm::json::Array const& entries,
                 llvm::StringRef section,
                 llvm::function_ref<llvm::Error(llvm::StringRef, llvm::StringRef)> add) {
    for (auto [index, entry] : llvm::enumerate(entries)) {
        auto const field{(section + "[" + llvm::Twine(index) + "]").str()};
        auto const name{entry.getAsString()};
        if (!name) {
            return llvm::createStringError(field + ": expected a string");
        }
        if (auto error{add(*name, field)}) {
            return error;
        }
    }
    return llvm::Error::success();
}

static void
    resolve_specialised_type(SpecialisedTypes& types, llvm::StringRef name, RestrictionMask mask) {
    if (name == "std::regex") {
        types.regex = mask;
    } else if (name == "ioj::Vector2d") {
        types.vector2d = mask;
    } else if (name == "ioj::Vector3d") {
        types.vector3d = mask;
    } else if (name == "ioj::Vector4d") {
        types.vector4d = mask;
    } else if (name == "ioj::Quaternion4d") {
        types.quaternion4d = mask;
    } else if (name == "ioj::Transform3d") {
        types.transform3d = mask;
    }
}

static llvm::Error check_sections(llvm::json::Object const& root) {
    constexpr llvm::StringRef sections[]{"types", "functions", "variables", "includes"};
    for (auto const& entry : root) {
        llvm::StringRef const key{entry.first};
        if (!llvm::is_contained(sections, key)) {
            return llvm::createStringError("unknown section '" + key + "'");
        }
    }
    for (auto section : sections) {
        if (!root.getArray(section)) {
            return llvm::createStringError(section + ": missing or not an array");
        }
    }
    return llvm::Error::success();
}

llvm::Error PolicyRestrictions::read_types(llvm::json::Array const& types, Preprocessor const& pp) {
    if (types.size() > max_types) {
        return llvm::createStringError("types: at most 63 restrictions are supported");
    }
    for (auto [index, entry] : llvm::enumerate(types)) {
        auto const field{("types[" + llvm::Twine(index) + "]").str()};
        auto const* object{entry.getAsObject()};
        if (!object) {
            return llvm::createStringError(field + ": expected an object");
        }
        for (auto const& member : *object) {
            llvm::StringRef const key{member.first};
            if (key != "name" && key != "factories") {
                return llvm::createStringError(field + ": unknown key '" + key + "'");
            }
        }
        auto const name{object->getString("name")};
        if (!name) {
            return llvm::createStringError(field + ".name: expected a string");
        }
        if (auto error{types_.add(*name, Category::type, pp, field + ".name")}) {
            return error;
        }
        auto const mask{RestrictionMask{1} << index};
        resolve_specialised_type(specialised_, *name, mask);

        if (!object->get("factories")) {
            continue;
        }
        auto const* factories{object->getArray("factories")};
        if (!factories) {
            return llvm::createStringError(field + ".factories: expected an array");
        }
        auto const add_factory{
            [&](llvm::StringRef factory, llvm::StringRef location) -> llvm::Error {
                if (auto error{factories_.add(factory, Category::function, pp, location)}) {
                    return error;
                }
                factory_masks_.push_back(mask);
                return llvm::Error::success();
            }};
        if (auto error{read_strings(*factories, field + ".factories", add_factory)}) {
            return error;
        }
    }
    return llvm::Error::success();
}

llvm::Expected<PolicyRestrictions> PolicyRestrictions::load(llvm::StringRef path,
                                                            llvm::StringRef expected_sha256,
                                                            Preprocessor const& pp) {
    auto buffer{llvm::MemoryBuffer::getFile(path)};
    if (!buffer) {
        return llvm::errorCodeToError(buffer.getError());
    }
    auto const text{(*buffer)->getBuffer()};
    if (!expected_sha256.empty()) {
        auto const digest{llvm::SHA256::hash(llvm::arrayRefFromStringRef(text))};
        if (!expected_sha256.equals_insensitive(llvm::toHex(digest))) {
            return llvm::createStringError("config-sha256 mismatch: reconfigure the build");
        }
    }

    auto parsed{llvm::json::parse(text)};
    if (!parsed) {
        return parsed.takeError();
    }
    if (auto error{check_duplicate_keys(text)}) {
        return error;
    }

    auto const* root{parsed->getAsObject()};
    if (!root) {
        return llvm::createStringError("expected a configuration object");
    }
    if (auto error{check_sections(*root)}) {
        return error;
    }

    PolicyRestrictions result;
    if (auto error{result.read_types(*root->getArray("types"), pp)}) {
        return error;
    }

    auto const add_function{[&](llvm::StringRef name, llvm::StringRef field) {
        return result.functions_.add(name, Category::function, pp, field);
    }};
    if (auto error{read_strings(*root->getArray("functions"), "functions", add_function)}) {
        return error;
    }
    auto const add_variable{[&](llvm::StringRef name, llvm::StringRef field) {
        return result.variables_.add(name, Category::variable, pp, field);
    }};
    if (auto error{read_strings(*root->getArray("variables"), "variables", add_variable)}) {
        return error;
    }
    auto const add_include{[&](llvm::StringRef name, llvm::StringRef field) -> llvm::Error {
        if (name.empty() || name.trim() != name ||
            name.find_first_of("<>\"") != llvm::StringRef::npos ||
            llvm::any_of(name, [](unsigned char c) { return c < 32 || c == 127; })) {
            return llvm::createStringError(field + ": expected a filename without delimiters");
        }
        auto const index{static_cast<unsigned>(result.includes_.size())};
        if (!result.include_indexes_.try_emplace(name, index).second) {
            return llvm::createStringError(field + ": duplicate include '" + name + "'");
        }
        result.includes_.push_back(name.str());
        return llvm::Error::success();
    }};
    if (auto error{read_strings(*root->getArray("includes"), "includes", add_include)}) {
        return error;
    }
    return result;
}

RestrictionMask PolicyRestrictions::type_mask(NamedDecl const* declaration) const {
    if (!declaration || !isa<RecordDecl, ClassTemplateDecl>(declaration)) {
        return 0;
    }
    auto const index{types_.find(*declaration)};
    return index ? RestrictionMask{1} << *index : 0;
}

RestrictionMask PolicyRestrictions::factory_mask(NamedDecl const* declaration) const {
    if (!declaration || !isa<FunctionDecl, FunctionTemplateDecl>(declaration)) {
        return 0;
    }
    auto const index{factories_.find(*declaration)};
    return index ? factory_masks_[*index] : 0;
}

std::optional<unsigned> PolicyRestrictions::function_index(NamedDecl const& declaration) const {
    return functions_.find(declaration);
}

std::optional<unsigned> PolicyRestrictions::variable_index(NamedDecl const& declaration) const {
    return variables_.find(declaration);
}

std::optional<unsigned> PolicyRestrictions::include_index(llvm::StringRef filename) const {
    auto const found{include_indexes_.find(filename)};
    if (found == include_indexes_.end()) {
        return std::nullopt;
    }
    return found->second;
}

} // namespace clang::ioj
