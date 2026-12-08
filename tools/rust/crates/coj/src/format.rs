use serde::Deserialize;
use std::collections::BTreeSet;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

#[derive(clap::Parser)]
#[command(name = "coj format")]
struct Arguments {
    #[arg(long, conflicts_with = "changed")]
    all: bool,
    #[arg(long)]
    changed: bool,
    #[arg(short = 'j', long, default_value_t = std::thread::available_parallelism().map_or(1, |n| n.get().min(16)) as u32, value_parser = clap::value_parser!(u32).range(1..))]
    jobs: u32,
    #[arg(long)]
    verbose: bool,
}

#[derive(Deserialize)]
#[serde(rename_all = "PascalCase")]
struct Policy {
    roots: Vec<PathBuf>,
    extensions: Vec<String>,
    excluded_components: Vec<String>,
}

impl Policy {
    fn includes(&self, path: &Path) -> bool {
        self.roots
            .iter()
            .any(|r| r == Path::new(".") || path.starts_with(r))
            && !path.components().any(|c| {
                self.excluded_components
                    .iter()
                    .any(|s| c.as_os_str().eq_ignore_ascii_case(s))
            })
            && path.extension().is_some_and(|ext| {
                self.extensions
                    .iter()
                    .any(|s| ext.eq_ignore_ascii_case(s.trim_start_matches('.')))
            })
    }
}

fn filenames(root: &Path, args: &[&str], paths: &mut BTreeSet<PathBuf>) -> Result<(), String> {
    let output = Command::new("git")
        .current_dir(root)
        .args(args)
        .output()
        .map_err(|e| e.to_string())?;
    if !output.status.success() {
        return Err(String::from_utf8_lossy(&output.stderr).into_owned());
    }
    let names = std::str::from_utf8(&output.stdout).map_err(|e| e.to_string())?;
    paths.extend(
        names
            .split('\0')
            .filter(|s| !s.is_empty())
            .map(PathBuf::from),
    );
    Ok(())
}

pub fn run(arguments: &[std::ffi::OsString]) -> Result<i32, String> {
    use clap::Parser;
    let args = Arguments::parse_from(
        std::iter::once(std::ffi::OsString::from("coj format")).chain(arguments.iter().cloned()),
    );
    let root = crate::worktree_root()?
        .canonicalize()
        .map_err(|e| e.to_string())?;
    let policy: Policy = serde_json::from_slice(
        &fs::read(root.join(".code-format.json")).map_err(|e| format!(".code-format.json: {e}"))?,
    )
    .map_err(|e| format!(".code-format.json: {e}"))?;
    let mut paths = BTreeSet::new();
    let tracked = if args.changed {
        filenames(
            &root,
            &["diff", "--cached", "--name-only", "-z"],
            &mut paths,
        )?;
        "--modified"
    } else {
        "--cached"
    };
    filenames(
        &root,
        &["ls-files", tracked, "--others", "--exclude-standard", "-z"],
        &mut paths,
    )?;

    let mut files = Vec::new();
    for path in paths.into_iter().filter(|p| policy.includes(p)) {
        let file = root.join(&path);
        if file.is_file()
            && file
                .canonicalize()
                .map_err(|e| format!("{}: {e}", path.display()))?
                .starts_with(&root)
        {
            files.push(path);
        }
    }

    let workers = args.jobs as usize;
    let failed = std::thread::scope(|scope| {
        let mut threads = Vec::new();
        for chunk in files.chunks(files.len().div_ceil(workers).max(1)) {
            let root = &root;
            threads.push(scope.spawn(move || {
                let mut failed = false;
                for path in chunk {
                    if args.verbose {
                        println!("Formatting {}", path.display());
                    }
                    match Command::new("clang-format")
                        .current_dir(root)
                        .arg("-i")
                        .arg("--")
                        .arg(path)
                        .status()
                    {
                        Ok(status) if status.success() => continue,
                        Ok(status) => eprintln!("ERROR formatting {}: {status}", path.display()),
                        Err(e) => eprintln!("ERROR formatting {}: {e}", path.display()),
                    }
                    failed = true;
                }
                failed
            }));
        }
        threads
            .into_iter()
            .fold(false, |failed, worker| worker.join().unwrap() || failed)
    });
    if failed {
        return Ok(1);
    }
    println!("Successfully formatted {} files.", files.len());
    Ok(0)
}
