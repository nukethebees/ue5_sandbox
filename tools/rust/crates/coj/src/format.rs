use serde::Deserialize;
use std::collections::BTreeSet;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

#[derive(clap::Args)]
pub(super) struct Arguments {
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

pub fn run(args: Arguments) -> Result<i32, String> {
    let status = Command::new("cmake")
        .args(["--workflow", "--preset", "format"])
        .current_dir(crate::worktree_root()?)
        .env("COJ_FORMAT_CHANGED", if args.changed { "1" } else { "0" })
        .env("COJ_FORMAT_VERBOSE", if args.verbose { "1" } else { "0" })
        .env("COJ_FORMAT_JOBS", args.jobs.to_string())
        .status()
        .map_err(|e| e.to_string())?;
    Ok(status.code().unwrap_or(1))
}

pub fn files(mut args: Arguments, lispb: &Path) -> Result<i32, String> {
    args.changed |= std::env::var("COJ_FORMAT_CHANGED").as_deref() == Ok("1");
    args.verbose |= std::env::var("COJ_FORMAT_VERBOSE").as_deref() == Ok("1");
    if let Ok(jobs) = std::env::var("COJ_FORMAT_JOBS") {
        args.jobs = jobs.parse::<u32>().map_err(|e| e.to_string())?.max(1);
    }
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

    let mut manifests = BTreeSet::new();
    filenames(
        &root,
        &[
            "ls-files",
            "--cached",
            "--others",
            "--exclude-standard",
            "-z",
            "--",
            ".lispb-outputs",
            ":(glob)**/.lispb-outputs",
        ],
        &mut manifests,
    )?;
    let mut generated = BTreeSet::new();
    for manifest in manifests {
        if !root.join(&manifest).is_file() {
            continue;
        }
        let contents = fs::read_to_string(root.join(&manifest)).map_err(|e| e.to_string())?;
        let mut lines = contents.lines();
        if lines.next() != Some("lispb-outputs-v2") {
            return Err(format!(
                "Invalid generated output inventory: {}",
                manifest.display()
            ));
        }
        for line in lines {
            let path = line.split('\t').next().unwrap();
            generated.insert(manifest.parent().unwrap().join(path));
        }
    }
    let mut files = Vec::new();
    for path in paths.into_iter().filter(|p| policy.includes(p)) {
        let file = root.join(&path);
        if !generated.contains(&path)
            && file.is_file()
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
                    if path
                        .extension()
                        .is_some_and(|ext| ext.eq_ignore_ascii_case("lispb"))
                    {
                        continue;
                    }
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
    for path in &files {
        let ext = path
            .extension()
            .and_then(|ext| ext.to_str())
            .unwrap_or_default()
            .to_ascii_lowercase();
        if !matches!(
            ext.as_str(),
            "lispb" | "cpp" | "h" | "hpp" | "cc" | "cxx" | "hh" | "hxx" | "inl"
        ) {
            continue;
        }
        if ext != "lispb"
            && !fs::read(root.join(path))
                .map_err(|e| e.to_string())?
                .windows(7)
                .any(|s| s == b"\"lispb(")
        {
            continue;
        }
        let status = Command::new(lispb)
            .current_dir(&root)
            .args(["fmt", "all"])
            .arg(path)
            .status()
            .map_err(|e| e.to_string())?;
        if !status.success() {
            return Ok(status.code().unwrap_or(1));
        }
    }
    println!("Successfully formatted {} files.", files.len());
    Ok(0)
}
