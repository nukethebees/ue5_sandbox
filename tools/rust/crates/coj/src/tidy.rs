use serde::Deserialize;
use std::collections::BTreeMap;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

#[derive(clap::Args)]
pub(super) struct Scope {
    #[arg(long, default_value = "native")]
    scope: String,
    #[arg(long)]
    build_dir: PathBuf,
    #[arg(long, short = 'j', default_value_t = 0)]
    jobs: u32,
}

#[derive(clap::Subcommand)]
pub(super) enum Audit {
    /// Audit native C++ policy using syntax-only compilation.
    Policy(Scope),
    /// Run LLVM analysis using revision-local scopes.
    Tidy {
        #[command(flatten)]
        scope: Scope,
        /// Append clang-tidy check globs to the repository audit configuration.
        #[arg(long, allow_hyphen_values = true)]
        checks: Option<String>,
    },
}

fn regex_escape(text: &str) -> String {
    let mut result = String::new();
    for character in text.chars() {
        if "\\.^$|?*+()[]{}".contains(character) {
            result.push('\\');
        }
        result.push(character);
    }
    result
}

fn source_filter(root: &Path, scope: &str) -> Result<String, String> {
    #[derive(Deserialize)]
    struct AuditScopes {
        scopes: BTreeMap<String, Vec<String>>,
        source_filter: String,
    }
    let path = root.join(".clang-tidy-scopes.json");
    let policy: AuditScopes = serde_json::from_slice(
        &fs::read(&path).map_err(|error| format!("Cannot read {}: {error}", path.display()))?,
    )
    .map_err(|error| format!("Invalid audit scope policy: {error}"))?;
    let directories = policy
        .scopes
        .get(scope)
        .ok_or_else(|| format!("Unknown audit scope '{scope}'"))?;
    let relative_filter = policy.source_filter;
    let native = regex_escape(&root.join("native").to_string_lossy().replace('\\', "/"))
        .replace('/', "[/\\\\]");
    let scope_filter = if directories.is_empty() {
        String::new()
    } else {
        let names = directories
            .iter()
            .map(|name| regex_escape(name))
            .collect::<Vec<_>>();
        format!("(?=^{native}[/\\\\](?:{})[/\\\\])", names.join("|"))
    };
    Ok(format!("{scope_filter}^{native}[/\\\\]{relative_filter}"))
}

pub fn run(audit: Audit) -> Result<i32, String> {
    let (args, name) = match &audit {
        Audit::Tidy { scope, .. } => (scope, "clang-tidy"),
        Audit::Policy(scope) => (scope, "policy"),
    };
    let root = crate::worktree_root()?;
    let filter = source_filter(&root, &args.scope)?;
    let build = std::path::absolute(&args.build_dir).map_err(|error| error.to_string())?;
    let mut command = Command::new("python");
    command.arg("-u");
    match &audit {
        Audit::Policy(_) => {
            command
                .args(["tools/llvm/policy/audit.py", "--build-dir"])
                .arg(&build)
                .arg("--source-filter")
                .arg(filter)
                .arg("--jobs")
                .arg(args.jobs.to_string())
                .current_dir(&root);
        }
        Audit::Tidy { checks, .. } => {
            let runner = std::env::split_paths(&std::env::var_os("PATH").unwrap_or_default())
                .map(|dir| dir.join("run-clang-tidy"))
                .find(|path| path.is_file())
                .ok_or("run-clang-tidy is missing from PATH")?;
            command
                .arg(runner)
                .args(["-quiet", "-clang-tidy-binary"])
                .arg("clang-tidy")
                .arg("-p")
                .arg(&build)
                .arg("-j")
                .arg(args.jobs.to_string())
                .args(checks.as_ref().map(|checks| format!("-checks={checks}")))
                .arg(filter)
                .current_dir(root.join("native"));
        }
    }
    let status = command
        .status()
        .map_err(|e| format!("Cannot launch {name} audit: {e}"))?;
    Ok(status.code().unwrap_or(1))
}
