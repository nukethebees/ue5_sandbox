#include "script_bindings.h"

#include "gc_protection.h"
#include "sandbox_policy.h"
#include "script_files.h"
#include <ioj/ascii.h>
#include <ioj/file_manager.h>
#include <ioj/files.h>
#include <ioj/paths.h>
#include <ioj/require.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace ioj::s7::detail {

auto prepare_loader_factory(s7_scheme* const scheme) -> s7_pointer {
    // Read and evaluate captured forms inside Scheme so errors and continuation
    // exits reach the wind handler without crossing a resource-owning C++ frame.
    return s7_eval_c_string(scheme, R"(
        (let ((host-evaluate eval)
              (host-open-input-string open-input-string)
              (host-read read)
              (host-eof? eof-object?)
              (host-close-input-port close-input-port)
              (host-sublet sublet)
              (host-let-ref let-ref)
              (host-varlet varlet)
              (host-defined? defined?)
              (sandbox-root (rootlet))
              (host-catch catch))
          (define (read-module source load)
            (let ((env (host-sublet sandbox-root))
                  (exports ())
                  (imports ())
                  (port (host-open-input-string source)))
              (define (declare name)
                (unless (symbol? name) (error 'module-error "Invalid export"))
                (when (memq name exports) (error 'module-error "Duplicate export"))
                (set! exports (cons name exports)))
              (define (import-names form)
                (unless (and (list? form) (pair? (cdr form)) (string? (cadr form))
                             (pair? (cddr form)))
                  (error 'module-error "Expected an import path and names"))
                (let ((module (load (cadr form))))
                  (for-each
                    (lambda (spec)
                      (unless (or (symbol? spec)
                                  (and (list? spec) (= (length spec) 2)
                                       (symbol? (car spec)) (symbol? (cadr spec))))
                        (error 'module-error "Invalid import"))
                      (let ((local (if (pair? spec) (cadr spec) spec)))
                        (when (host-defined? local env #t)
                          (error 'module-error "Duplicate local binding"))
                        (let ((value (module (if (pair? spec) (car spec) spec))))
                          (host-varlet env local (if (or (procedure? value) (macro? value)) value (deep-copy value))))
                        (set! imports (cons local imports))))
                    (cddr form))))
              (define (evaluate-form form)
                (case (and (pair? form) (car form))
                  ((export) (for-each declare (cdr form)))
                  ((import) (import-names form))
                  ((begin) (for-each evaluate-form (cdr form)))
                  (else
                    (when (and (pair? form) (memq (car form) '(define define* define-constant define-macro))
                               (pair? (cdr form))
                               (memq (if (pair? (cadr form)) (caadr form) (cadr form)) imports))
                      (error 'module-error "Duplicate local binding"))
                    (host-evaluate form env))))
              (dynamic-wind
                (lambda () #f)
                (lambda ()
                  (let loop ((form (host-read port)))
                    (unless (host-eof? form)
                      (evaluate-form form)
                      (loop (host-read port))))
                  (for-each
                    (lambda (name)
                      (unless (host-defined? name env #t)
                        (error 'module-error "Undefined export")))
                    exports))
                (lambda () (host-close-input-port port)))
              (lambda (name)
                (unless (memq name exports)
                  (error 'module-error "Missing export"))
                (host-let-ref env name))))
          (lambda (context resolve complete abort on-error)
            (define (read-resolved sources resolution)
              (define (load path) (import-resolved sources (resolve context sources path)))
              (let ((token (car resolution)) (finished #f))
                (dynamic-wind
                  (lambda ()
                    (when finished
                      (error 'module-error "Cannot reenter a finished module import.")))
                  (lambda ()
                    (let ((module (read-module (cadr resolution) load)))
                      (complete context token module (caddr resolution))
                      (set! finished #t)
                      module))
                  (lambda ()
                    (unless finished
                      (abort context token)
                      (set! finished #t))))))
            (define (import-resolved sources resolution)
              (if (procedure? resolution) resolution (read-resolved sources resolution)))
            (lambda (sources resolution name)
              (host-catch #t (lambda () ((import-resolved sources resolution) name)) on-error)))))");
}

ScriptBindings::ScriptBindings(s7_scheme* const scheme, InterpreterOptions options)
    : scheme_{scheme}
    , module_input_{options.module_input} {
    if (module_input_) {
        auto const file{configuration_.open_read(configuration_.register_path(module_input_->path),
                                                 ReadSharing::ReadDelete)};
        require(file.has_value(), "S7 module file unavailable");
        auto const identity{file_identity(*file)};
        require(identity.has_value(), "Cannot identify S7 module");
        module_identity_ = *identity;
    }

    if (options.script_library_root_utf8) {
        library_root_ = configuration_.register_path(*options.script_library_root_utf8);
    }
}

auto ScriptBindings::finish_load(LoadToken token) -> ActiveLoad {
    auto const active{std::ranges::find(active_loads_, token, &ActiveLoad::token)};
    require(active != active_loads_.end(), "Invalid S7 loader state");
    auto load{std::move(*active)};
    std::move(active + 1, active_loads_.end(), active);
    active_loads_.pop_back();
    return load;
}

void ScriptBindings::install(s7_pointer const factory, s7_pointer on_error) {
    GcProtection const resolve{
        scheme_,
        s7_make_function(
            scheme_, "#<sandbox-resolve-script>", resolve_callback, 3, 0, false, nullptr)};
    GcProtection const complete{
        scheme_,
        s7_make_function(
            scheme_, "#<sandbox-complete-script>", complete_callback, 4, 0, false, nullptr)};
    GcProtection const abort{
        scheme_,
        s7_make_function(scheme_, "#<sandbox-abort-script>", abort_callback, 2, 0, false, nullptr)};
    GcProtection const owner{scheme_, s7_make_c_pointer(scheme_, this)};
    GcProtection const functions{
        scheme_,
        s7_apply_function(
            scheme_,
            factory,
            s7_list(
                scheme_, 5, owner.get(), resolve.get(), complete.get(), abort.get(), on_error))};
    import_export_.emplace(scheme_, functions.get());
}
auto ScriptBindings::import_value(S7Sources& sources,
                                  std::string_view directory,
                                  std::string_view path,
                                  char const* export_name,
                                  S7FileIndex* source) -> s7_pointer {
    return import_resolved(sources, resolve(sources, directory, path, source), export_name);
}

auto ScriptBindings::import_source_value(S7Sources& sources,
                                         std::string_view source,
                                         char const* export_name) -> s7_pointer {
    require(std::in_range<s7_int>(source.size()), "S7 import too large");
    return import_resolved(
        sources, make_resolution(source, S7FileIndex::Invalid, {}, ModuleMatch::No), export_name);
}

auto ScriptBindings::import_resolved(S7Sources& sources, s7_pointer value, char const* export_name)
    -> s7_pointer {
    GcProtection const resolution{scheme_, value};
    GcProtection const store{scheme_, s7_make_c_pointer(scheme_, &sources)};
    return s7_call(
        scheme_,
        import_export_->get(),
        s7_list(scheme_, 3, store.get(), resolution.get(), s7_make_symbol(scheme_, export_name)));
}
auto ScriptBindings::context(s7_pointer const arguments) -> ScriptBindings& {
    auto const value{s7_car(arguments)};
    require(s7_is_c_pointer(value), "Invalid S7 loader state");
    auto* const owner{static_cast<ScriptBindings*>(s7_c_pointer(value))};
    require(owner != nullptr, "Invalid S7 loader state");
    return *owner;
}
auto ScriptBindings::resolve_callback(s7_scheme*, s7_pointer const arguments) -> s7_pointer {
    auto& sources{*static_cast<S7Sources*>(s7_c_pointer(s7_cadr(arguments)))};
    auto const path{s7_caddr(arguments)};
    require(s7_is_string(path), "Invalid import path");
    auto& bindings{context(arguments)};
    require(bindings.library_root_ != FileId{}, "Missing S7 library root");
    return bindings.resolve(sources,
                            bindings.configuration_.path(bindings.library_root_),
                            {s7_string(path), static_cast<std::size_t>(s7_string_length(path))},
                            nullptr);
}
auto ScriptBindings::complete_callback(s7_scheme* const scheme, s7_pointer const arguments)
    -> s7_pointer {
    auto& bindings{context(arguments)};
    auto const load{bindings.finish_load({s7_integer(s7_cadr(arguments))})};
    auto const index{static_cast<S7FileIndex>(s7_integer(s7_cadddr(arguments)))};
    if (index != S7FileIndex::Invalid) {
        bindings.modules_.emplace_back(scheme, s7_caddr(arguments), index, load.file);
    }
    if (load.match == ModuleMatch::Yes) {
        bindings.module_input_->imported = true;
    }
    return s7_unspecified(scheme);
}
auto ScriptBindings::abort_callback(s7_scheme* const scheme, s7_pointer const arguments)
    -> s7_pointer {
    context(arguments).finish_load({s7_integer(s7_cadr(arguments))});
    return s7_unspecified(scheme);
}
auto ScriptBindings::resolve(S7Sources& sources,
                             std::string_view directory,
                             std::string_view path,
                             S7FileIndex* captured_source) -> s7_pointer {
    require_script_path(path);

    auto& files{sources.files()};
    auto const root_handle{files.open_directory(files.register_path(directory))};
    require(root_handle.has_value(), "S7 file unavailable");

    FrameArray<char> root_buffer;
    auto const root{final_path(*root_handle, root_buffer)};
    require(root.has_value(), "S7 file unavailable");

    FrameArray<char> joined;
    auto const file{files.open_read(files.register_path(paths::join(*root, path, joined)),
                                    ReadSharing::ReadDelete)};
    require(file.has_value(), "S7 file unavailable");

    FrameArray<char> resolved;
    auto const candidate{final_path(*file, resolved)};
    require(candidate && within_root(*root, *candidate), "Invalid S7 library path");

    auto const id{files.register_path(*candidate)};
    bool matches{};
    if (module_identity_) {
        auto const identity{file_identity(*file)};
        require(identity.has_value(), "Cannot identify S7 module");
        matches = *identity == *module_identity_;
    }
    // Compare the registered spellings directly so keys need no separate storage.
    auto const same_module = [&](FileId other) noexcept {
        return other != FileId{} &&
               (id == other || equals_ignore_case(files.path(other), files.path(id)));
    };
    for (auto const& module : modules_) {
        if (!same_module(module.file)) {
            continue;
        }

        if (captured_source) {
            *captured_source = module.source;
        }
        if (matches) {
            module_input_->imported = true;
        }
        return module.exports.get();
    }

    auto const active{std::ranges::find_if(active_loads_, same_module, &ActiveLoad::file)};
    require(active == active_loads_.end(), "Recursive import cycle");

    FrameArray<char> buffer;
    std::string_view bytes;
    if (matches && module_input_->draft) {
        bytes = *module_input_->draft;
    } else {
        auto const read{files.read(*file, buffer)};
        require(read.has_value(), "S7 read failed");
        bytes = *read;
    }

    require(std::in_range<s7_int>(bytes.size()), "S7 import too large");
    auto const index{sources.insert(id, bytes)};
    if (captured_source) {
        *captured_source = index;
    }
    return make_resolution(
        sources.source(index), index, id, matches ? ModuleMatch::Yes : ModuleMatch::No);
}

auto ScriptBindings::make_resolution(std::string_view source,
                                     S7FileIndex index,
                                     FileId file,
                                     ModuleMatch match) -> s7_pointer {
    require(next_token_.value < std::numeric_limits<std::int64_t>::max(),
            "S7 import identity exhausted");

    auto const load{next_token_};
    ++next_token_.value;
    active_loads_.push_back({load, file, match});

    if (source.starts_with("\xef\xbb\xbf")) {
        source.remove_prefix(3);
    }
    GcProtection const body{scheme_,
                            s7_make_string_with_length(scheme_,
                                                       source.empty() ? "" : source.data(),
                                                       static_cast<s7_int>(source.size()))};
    GcProtection const token{scheme_, s7_make_integer(scheme_, load.value)};
    return s7_list(
        scheme_, 3, token.get(), body.get(), s7_make_integer(scheme_, std::to_underlying(index)));
}
}
