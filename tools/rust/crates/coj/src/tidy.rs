use clap::Parser;
use serde::Deserialize;
use std::collections::BTreeMap;
use std::ffi::OsString;
use std::fs::{self, File};
use std::io::{BufRead, BufReader, Write};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::Mutex;

#[derive(clap::Args)]
struct Scope {
    #[arg(long, default_value = "native")]
    scope: String,
    #[arg(long)]
    build_dir: PathBuf,
    #[arg(long, short = 'j', default_value_t = 0)]
    jobs: u32,
}

#[derive(Parser)]
#[command(name = "coj")]
enum Audit {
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

fn llvm_tool(names: &[&str]) -> Result<PathBuf, String> {
    let directories = match std::env::var_os("LLVM_ROOT").filter(|root| !root.is_empty()) {
        Some(root) => vec![PathBuf::from(root).join("bin")],
        None => std::env::split_paths(&std::env::var_os("PATH").unwrap_or_default()).collect(),
    };
    for directory in directories {
        for name in names {
            for suffix in if cfg!(windows) {
                &[".exe", ""][..]
            } else {
                &[""][..]
            } {
                let path = directory.join(format!("{name}{suffix}"));
                if path.is_file() {
                    return std::path::absolute(path).map_err(|error| error.to_string());
                }
            }
        }
    }
    Err(format!(
        "Cannot find {} using LLVM_ROOT/bin or PATH",
        names.join(" / ")
    ))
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

fn tee(reader: impl std::io::Read, log: &Mutex<File>) -> std::io::Result<()> {
    let mut reader = BufReader::new(reader);
    let mut line = Vec::new();
    while reader.read_until(b'\n', &mut line)? != 0 {
        let mut log = log.lock().unwrap();
        log.write_all(&line)?;
        std::io::stdout().write_all(&line)?;
        line.clear();
    }
    Ok(())
}

pub fn run(arguments: &[OsString]) -> Result<i32, String> {
    let audit = match Audit::try_parse_from(
        std::iter::once(OsString::from("coj")).chain(arguments.iter().cloned()),
    ) {
        Ok(audit) => audit,
        Err(error) => {
            let _ = error.print();
            return Ok(error.exit_code());
        }
    };
    let (args, name) = match &audit {
        Audit::Tidy { scope, .. } => (scope, "clang-tidy"),
        Audit::Policy(scope) => (scope, "policy"),
    };
    let root = crate::worktree_root()?;
    let filter = source_filter(&root, &args.scope)?;
    let build = std::path::absolute(&args.build_dir).map_err(|error| error.to_string())?;
    if !build.join("compile_commands.json").is_file() {
        return Err(format!(
            "No compile_commands.json in {}; configure the analysis build first",
            build.display()
        ));
    }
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
            command
                .arg(llvm_tool(&["run-clang-tidy", "run-clang-tidy.py"])?)
                .args(["-quiet", "-clang-tidy-binary"])
                .arg(llvm_tool(&["clang-tidy"])?)
                .arg("-p")
                .arg(&build)
                .arg("-j")
                .arg(args.jobs.to_string())
                .args(checks.as_ref().map(|checks| format!("-checks={checks}")))
                .arg(filter)
                .current_dir(root.join("native"));
        }
    }
    let name = if args.scope == "native" {
        name.to_owned()
    } else {
        format!("{name}-{}", args.scope)
    };
    let log_path = build.join(format!("{name}.log"));
    println!("Analyzing {} (log: {})", args.scope, log_path.display());
    let log = Mutex::new(File::create(log_path).map_err(|error| error.to_string())?);
    let mut child = command
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|error| format!("Cannot launch {name} audit: {error}"))?;
    let stdout = child.stdout.take().unwrap();
    let stderr = child.stderr.take().unwrap();
    let (out, err) = std::thread::scope(|scope| {
        let out = scope.spawn(|| tee(stdout, &log));
        let err = scope.spawn(|| tee(stderr, &log));
        (out.join().unwrap(), err.join().unwrap())
    });
    let status = child.wait().map_err(|error| error.to_string())?;
    out.and(err)
        .map_err(|error| format!("Cannot write audit log: {error}"))?;
    Ok(status.code().unwrap_or(1))
}
