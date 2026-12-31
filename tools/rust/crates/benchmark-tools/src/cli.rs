use clap::{Args, Parser, Subcommand, ValueEnum};
use std::path::PathBuf;

#[derive(Parser)]
#[command(
    name = "benchmark-tools",
    about = "Run benchmarks, compare revisions, and regenerate reports"
)]
pub struct Cli {
    #[command(subcommand)]
    pub command: Command,
}

#[derive(Subcommand)]
pub enum Command {
    /// Run an authored ioj simulation level.
    IojSimulation(SimulationOptions),
    /// Run the same level across two revisions.
    Compare(CompareOptions),
    /// Summarize zones in a saved Tracy capture.
    #[command(
        after_help = "Requires matching tracy-csvexport on PATH. Time windows select by invocation start without clipping duration.\nPercentiles use exact nearest-rank values; exceeding event/zone limits fails rather than sampling."
    )]
    TracyReport(TracyOptions),
}

pub fn finite(min: f64, max: f64) -> impl Fn(&str) -> Result<f64, String> + Clone {
    move |text| {
        text.parse::<f64>()
            .ok()
            .filter(|v| v.is_finite() && (min..=max).contains(v))
            .ok_or_else(|| format!("expected a finite number from {min} to {max}"))
    }
}

#[derive(Args)]
pub struct SimulationOptions {
    #[arg(long)]
    pub level: PathBuf,
    #[arg(long, value_parser = finite(f64::MIN_POSITIVE, f64::MAX))]
    pub seconds: f64,
    #[arg(long, default_value_t = 1, value_parser = clap::value_parser!(u32).range(1..=100))]
    pub game_speed: u32,
    #[arg(long)]
    pub profiling: bool,
    #[arg(long, default_value = crate::ioj::BENCHMARK_PRESET)]
    pub build_preset: String,
    #[arg(long)]
    pub skip_build: bool,
}

#[derive(Args)]
pub struct CompareOptions {
    #[arg(long)]
    pub baseline: String,
    /// Compare a second commit; otherwise use the current checkout, including edits.
    #[arg(long)]
    pub candidate: Option<String>,
    /// Script path relative to each revision's root.
    #[arg(long)]
    pub level: String,
    #[arg(long, default_value_t = 5.0, value_parser = finite(0.001, 180.0))]
    pub seconds: f64,
    #[arg(long, default_value_t = 1, value_parser = clap::value_parser!(u32).range(1..=100))]
    pub game_speed: u32,
    #[arg(long)]
    pub profiling: bool,
    /// Complete pairs alternating AB/BA (default: 2).
    #[arg(long, conflicts_with = "order", value_parser = clap::value_parser!(u32).range(1..=100))]
    pub repetitions: Option<u32>,
    /// Explicit balanced A/B order, such as ABAB or AABB; replaces repetitions.
    #[arg(long)]
    pub order: Option<String>,
    #[arg(long)]
    pub baseline_worktree: Option<String>,
    #[arg(long, requires = "candidate")]
    pub candidate_worktree: Option<String>,
    #[arg(long, default_value = ".local/benchmarks/compare")]
    pub output_dir: PathBuf,
    #[arg(long, conflicts_with = "skip_build")]
    pub prepare_only: bool,
    #[arg(long, requires = "baseline_worktree")]
    pub skip_build: bool,
    #[arg(long)]
    pub keep_worktrees: bool,
}

#[derive(Clone, Copy, Debug, ValueEnum, serde::Serialize)]
#[serde(rename_all = "lowercase")]
pub enum TracySort {
    Total,
    Max,
    Mean,
    P95,
}

#[derive(Args)]
pub struct TracyOptions {
    #[arg(long)]
    pub trace: PathBuf,
    #[arg(long, default_value = "")]
    pub filter: String,
    #[arg(long, default_value_t = 0.0, value_parser = finite(0.0, 1e9))]
    pub from_seconds: f64,
    #[arg(long, value_parser = finite(0.0, 1e9))]
    pub to_seconds: Option<f64>,
    #[arg(long)]
    pub thread: Option<u64>,
    #[arg(long, value_enum, default_value = "total")]
    pub sort: TracySort,
    #[arg(long, default_value_t = 10, value_parser = clap::value_parser!(u32).range(1..=100))]
    pub top: u32,
    #[arg(long, default_value_t = 3, value_parser = clap::value_parser!(u32).range(0..=10))]
    pub worst: u32,
    #[arg(long, default_value_t = 5_000_000, value_parser = clap::value_parser!(u32).range(1..=100_000_000))]
    pub max_events: u32,
    #[arg(long)]
    pub output: Option<PathBuf>,
    #[arg(long = "self")]
    pub self_time: bool,
}
