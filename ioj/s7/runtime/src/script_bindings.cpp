#include "script_bindings.h"

#include "gc_protection.h"
#include "sandbox_policy.h"
#include "script_files.h"
#include <ioj/expected.h>

#include <cassert>
#include <limits>
#include <utility>

namespace ioj::s7::detail {
namespace {
auto matches_module(ModuleInput const& input, std::string const& resolved) -> bool {
    std::error_code error;
    return std::filesystem::equivalent(
        input.path, std::filesystem::path{std::u8string{resolved.begin(), resolved.end()}}, error);
}
}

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
              (host-format format))
          (define (read-module filename source load)
            (let ((env (host-sublet sandbox-root))
                  (exports ())
                  (imports ())
                  (port (host-open-input-string source)))
              (define (declare name)
                (unless (symbol? name) (error 'module-error "Invalid export ~S" name))
                (when (memq name exports) (error 'module-error "Duplicate export ~S" name))
                (set! exports (cons name exports)))
              (define (import-names form)
                (unless (and (list? form) (pair? (cdr form)) (string? (cadr form))
                             (pair? (cddr form)))
                  (error 'module-error "Expected an import path and names: ~S" form))
                (let ((module (load (cadr form))))
                  (for-each
                    (lambda (spec)
                      (unless (or (symbol? spec)
                                  (and (list? spec) (= (length spec) 2)
                                       (symbol? (car spec)) (symbol? (cadr spec))))
                        (error 'module-error "Invalid import ~S" spec))
                      (let ((local (if (pair? spec) (cadr spec) spec)))
                        (when (host-defined? local env #t)
                          (error 'module-error "Duplicate local binding ~S" local))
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
                      (error 'module-error "Duplicate local binding ~S" (cadr form)))
                    (host-evaluate form env))))
              (dynamic-wind
                (lambda () #f)
                (lambda ()
                  (catch #t
                    (lambda ()
                      (let loop ((form (host-read port)))
                        (unless (host-eof? form)
                          (evaluate-form form)
                          (loop (host-read port))))
                      (for-each
                        (lambda (name)
                          (unless (host-defined? name env #t)
                            (error 'module-error "Undefined export ~S" name)))
                        exports))
                    (lambda (type info)
                      (error type "~A: ~A" filename (apply host-format #f info)))))
                (lambda () (host-close-input-port port)))
              (lambda (name)
                (unless (memq name exports)
                  (error 'module-error "~A does not export ~S" filename name))
                (host-let-ref env name))))
          (lambda (context resolve complete abort)
            (define (read-resolved sources resolution)
              (define (load path) (import-resolved sources (resolve context sources path)))
              (when (string? resolution)
                (error 'module-error "~A" resolution))
              (let ((token (car resolution)) (finished #f))
                (dynamic-wind
                  (lambda ()
                    (when finished
                      (error 'module-error "Cannot reenter a finished module import.")))
                  (lambda ()
                    (let ((module (read-module (cadr resolution) (caddr resolution) load)))
                      (complete context token module (cadddr resolution))
                      (set! finished #t)
                      module))
                  (lambda ()
                    (unless finished
                      (abort context token)
                      (set! finished #t))))))
            (define (import-resolved sources resolution)
              (if (procedure? resolution) resolution (read-resolved sources resolution)))
            (lambda (sources resolution name)
              (catch #t
                (lambda () (cons #t ((import-resolved sources resolution) name)))
                (lambda (type info) (cons #f (apply host-format #f info))))))))");
}

auto load_failure(s7_scheme* const scheme, std::string const& message) -> s7_pointer {
    return s7_make_string(scheme, message.c_str());
}

ScriptBindings::ScriptBindings(s7_scheme* const scheme,
                               ScriptLoader& loader,
                               InterpreterOptions options)
    : scheme_{scheme}
    , loader_{loader}
    , options_{std::move(options)} {}

void ScriptBindings::install(s7_pointer const factory) {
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
            s7_list(scheme_, 4, owner.get(), resolve.get(), complete.get(), abort.get()))};
    import_export_.emplace(scheme_, functions.get());
}
auto ScriptBindings::import_value(S7Sources& sources,
                                  std::string_view directory,
                                  std::string_view path,
                                  char const* export_name,
                                  S7FileIndex* source) -> Resolution {
    return import_resolved(sources, resolve(sources, directory, path, source), export_name);
}

auto ScriptBindings::import_source_value(S7Sources& sources,
                                         std::string_view source,
                                         std::string_view label,
                                         char const* export_name) -> Resolution {
    if (source.size() > static_cast<std::size_t>(std::numeric_limits<s7_int>::max())) {
        return ioj::err<Resolution>(
            AstErrorCode::LimitExceeded, "$", "The import source size limit was exceeded.");
    }
    auto admission{loader_.begin_load(path_key(std::string{label}), source.size())};
    if (!admission) {
        return ioj::err<Resolution>(
            AstErrorCode::EvaluationFailed, "$", std::move(admission.error()));
    }
    return import_resolved(
        sources, make_resolution(label, source, *admission, S7FileIndex::Invalid), export_name);
}

auto ScriptBindings::import_resolved(S7Sources& sources, Resolution value, char const* export_name)
    -> Resolution {
    if (!value) {
        return value;
    }
    GcProtection const resolution{scheme_, *value};
    GcProtection const store{scheme_, s7_make_c_pointer(scheme_, &sources)};
    return s7_call(
        scheme_,
        import_export_->get(),
        s7_list(scheme_, 3, store.get(), resolution.get(), s7_make_symbol(scheme_, export_name)));
}
auto ScriptBindings::context(s7_pointer const arguments) -> ScriptBindings& {
    auto const value{s7_car(arguments)};
    assert(s7_is_c_pointer(value));
    auto* const owner{static_cast<ScriptBindings*>(s7_c_pointer(value))};
    assert(owner != nullptr);
    return *owner;
}
auto ScriptBindings::resolve_callback(s7_scheme* scheme, s7_pointer const arguments) -> s7_pointer {
    auto& sources{*static_cast<S7Sources*>(s7_c_pointer(s7_cadr(arguments)))};
    auto const path{s7_caddr(arguments)};
    if (!s7_is_string(path)) {
        return load_failure(scheme, "import requires a relative .scm path string.");
    }
    auto& bindings{context(arguments)};
    if (!bindings.options_.script_library_root_utf8) {
        return load_failure(scheme, "No script library root is configured for this runtime.");
    }
    auto result{
        bindings.resolve(sources,
                         *bindings.options_.script_library_root_utf8,
                         {s7_string(path), static_cast<std::size_t>(s7_string_length(path))},
                         nullptr)};
    return result ? *result : load_failure(scheme, result.error().message);
}
auto ScriptBindings::complete_callback(s7_scheme* const scheme, s7_pointer const arguments)
    -> s7_pointer {
    auto& bindings{context(arguments)};
    auto const path{bindings.loader_.complete_load({s7_integer(s7_cadr(arguments))})};
    auto const index{static_cast<S7FileIndex>(s7_integer(s7_cadddr(arguments)))};
    if (index != S7FileIndex::Invalid) {
        bindings.modules_.try_emplace(path, scheme, s7_caddr(arguments), index);
    }
    if (auto* input{bindings.options_.module_input}; input && matches_module(*input, path)) {
        input->imported = true;
    }
    return s7_unspecified(scheme);
}
auto ScriptBindings::abort_callback(s7_scheme* const scheme, s7_pointer const arguments)
    -> s7_pointer {
    context(arguments).loader_.abort_load({s7_integer(s7_cadr(arguments))});
    return s7_unspecified(scheme);
}
auto ScriptBindings::resolve(S7Sources& sources,
                             std::string_view directory,
                             std::string_view path,
                             S7FileIndex* captured_source) -> Resolution {
    auto file{open_script_file(directory, path)};
    if (!file) {
        return ioj::err<Resolution>(AstErrorCode::FileOpenFailed, "$", std::move(file.error()));
    }
    auto const key{path_key(file->narrow_path)};
    if (auto const found{modules_.find(key)}; found != modules_.end()) {
        if (captured_source) {
            *captured_source = found->second.source;
        }
        if (auto* input{options_.module_input}; input && matches_module(*input, key)) {
            input->imported = true;
        }
        return found->second.exports.get();
    }
    auto const* input{options_.module_input};
    auto const replacement{input && input->draft && matches_module(*input, file->narrow_path)
                               ? input->draft
                               : std::nullopt};
    auto const size{replacement ? replacement->size() : file->file_size};
    if (size > static_cast<std::size_t>(std::numeric_limits<s7_int>::max())) {
        return ioj::err<Resolution>(
            AstErrorCode::LimitExceeded, "$", "The import source size limit was exceeded.");
    }

    auto admission{loader_.begin_load(key, size)};
    if (!admission) {
        return ioj::err<Resolution>(
            AstErrorCode::EvaluationFailed, "$", std::move(admission.error()));
    }

    auto source{replacement ? ioj::ok<ScriptSourceResult>(*replacement)
                            : read_script_source(*file)};
    if (!source) {
        loader_.abort_load(*admission);
        return ioj::err<Resolution>(AstErrorCode::FileReadFailed, "$", std::move(source.error()));
    }
    auto const& resolved{file->narrow_path};
    auto index{sources.insert(std::u8string{resolved.begin(), resolved.end()}, *source)};
    if (!index) {
        loader_.abort_load(*admission);
        return std::unexpected{std::move(index.error())};
    }
    if (captured_source) {
        *captured_source = *index;
    }
    return make_resolution(key, sources.source(*index), *admission, *index);
}

auto ScriptBindings::make_resolution(std::string_view label,
                                     std::string_view source,
                                     LoadToken load,
                                     S7FileIndex index) -> s7_pointer {
    GcProtection const filename{
        scheme_,
        s7_make_string_with_length(scheme_, label.data(), static_cast<s7_int>(label.size()))};
    if (source.starts_with("\xef\xbb\xbf")) {
        source.remove_prefix(3);
    }
    GcProtection const body{
        scheme_,
        s7_make_string_with_length(scheme_, source.data(), static_cast<s7_int>(source.size()))};
    GcProtection const token{scheme_, s7_make_integer(scheme_, load.value)};
    return s7_list(scheme_,
                   4,
                   token.get(),
                   filename.get(),
                   body.get(),
                   s7_make_integer(scheme_, std::to_underlying(index)));
}
}
