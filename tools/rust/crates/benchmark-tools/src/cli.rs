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
    /// Measure stable fighter populations and generate charts.
    FighterSimulation(FighterOptions),
    /// Compare ioj simulation timings across revisions.
    #[command(
        after_help = "Results: raw JSON per process, captures.json, comparison.json/.csv/.md, SVG plots, source.diff."
    )]
    Compare(CompareOptions),
    /// Summarize zones in a saved Tracy capture.
    #[command(
        after_help = "Requires matching tracy-csvexport on PATH. Time windows select by invocation start without clipping duration.\nPercentiles use exact nearest-rank values; exceeding event/zone limits fails rather than sampling."
    )]
    TracyReport(TracyOptions),
    /// Generate SVG plots from saved JSON results.
    Plot(PlotOptions),
}

pub fn finite(min: f64, max: f64) -> impl Fn(&str) -> Result<f64, String> + Clone {
    move |text| {
        text.parse::<f64>()
            .ok()
            .filter(|v| v.is_finite() && (min..=max).contains(v))
            .ok_or_else(|| format!("expected a finite number from {min} to {max}"))
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, ValueEnum)]
pub enum PlotKind {
    Fighter,
    Comparison,
}

#[derive(Args)]
pub struct PlotOptions {
    #[arg(long, value_enum)]
    pub kind: PlotKind,
    #[arg(long)]
    pub input: PathBuf,
    #[arg(long)]
    pub output_dir: PathBuf,
}

#[derive(Clone, Debug, Parser)]
pub struct SimulationOptions {
    #[arg(long)]
    pub level: PathBuf,
    #[arg(long, value_parser = finite(f64::MIN_POSITIVE, f64::MAX))]
    pub seconds: f64,
    #[arg(long, default_value_t = 1, value_parser = clap::value_parser!(u32).range(1..))]
    pub game_speed: u32,
    /// Require steady saturation at the level's authored fighter cap.
    #[arg(long)]
    pub fighter_stress: bool,
    #[arg(long, default_value_t = 5.0, value_parser = finite(0.0, 86400.0))]
    pub warmup_seconds: f64,
    #[arg(long, default_value_t = 60.0, value_parser = finite(0.1, 86400.0))]
    pub saturation_timeout_seconds: f64,
    #[arg(long, default_value = "ioj-headless")]
    pub build_preset: String,
    #[arg(long)]
    pub skip_build: bool,
}

#[derive(Args)]
pub struct FighterOptions {
    /// Repeat to select fighter scripts in order (defaults to 2,000 and 4,000).
    #[arg(long)]
    pub level: Vec<String>,
    #[arg(long, default_value_t = 10.0, value_parser = finite(0.1, 86400.0))]
    pub seconds: f64,
    #[arg(long, default_value_t = 5.0, value_parser = finite(0.0, 86400.0))]
    pub warmup_seconds: f64,
    #[arg(long, default_value_t = 60.0, value_parser = finite(0.1, 86400.0))]
    pub saturation_timeout_seconds: f64,
    #[arg(long)]
    pub output_dir: Option<PathBuf>,
    #[arg(long)]
    pub skip_build: bool,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, ValueEnum)]
pub enum IojWorkload {
    FighterSimulation,
    IojSimulation,
}

#[derive(Args)]
pub struct CompareOptions {
    #[arg(long)]
    pub baseline: String,
    /// Compare a second commit; otherwise use the current checkout, including edits.
    #[arg(long)]
    pub candidate: Option<String>,
    #[arg(long, value_enum, default_value = "fighter-simulation")]
    pub workload: IojWorkload,
    /// Revision-relative script. Repeat for fighters, supply exactly one for ioj-simulation.
    #[arg(long)]
    pub level: Vec<String>,
    /// Simulated duration per case (default: fighter 10, ioj 5 seconds).
    #[arg(long, value_parser = finite(0.001, 180.0))]
    pub seconds: Option<f64>,
    /// Fighter steady-state warmup (default: 5 seconds).
    #[arg(long, value_parser = finite(0.0, 180.0))]
    pub warmup_seconds: Option<f64>,
    /// Fighter saturation limit (default: 60 seconds).
    #[arg(long, value_parser = finite(0.1, 180.0))]
    pub saturation_timeout_seconds: Option<f64>,
    /// Ioj simulation speed (default: 1).
    #[arg(long, value_parser = clap::value_parser!(u32).range(1..))]
    pub game_speed: Option<u32>,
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
