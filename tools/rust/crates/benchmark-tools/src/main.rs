mod cli;
mod compare;
mod ioj;
mod plots;
mod results;
mod revision;
mod support;
#[cfg(test)]
#[path = "../tests/unit/mod.rs"]
mod tests;
mod tracy;

use clap::Parser;
use cli::{Cli, Command};
use support::*;

fn dispatch_benchmark_command(args: &[String]) -> Result<()> {
    let cli = Cli::try_parse_from(
        std::iter::once("benchmark-tools").chain(args.iter().map(String::as_str)),
    )?;
    let root = || find_repository_root(&std::env::current_dir()?);
    match cli.command {
        Command::Plot(options) => plots::run(&options),
        Command::Compare(options) => compare::run_ioj_comparison(&options, &args[1..]),
        Command::TracyReport(options) => tracy::generate_tracy_report(&options),
        Command::IojSimulation(options) => {
            print!("{}", ioj::run_simulation_benchmark(&root()?, &options)?);
            Ok(())
        }
        Command::FighterSimulation(options) => ioj::run_fighter_benchmark(&root()?, &options),
    }
}
fn main() {
    let args: Vec<_> = std::env::args().skip(1).collect();
    if let Err(error) = dispatch_benchmark_command(&args) {
        if let Some(error) = error.downcast_ref::<clap::Error>() {
            error.exit();
        }
        eprintln!("benchmark-tools: {error}");
        std::process::exit(
            error
                .downcast_ref::<ProcessFailure>()
                .map_or(1, |failure| failure.0),
        );
    }
}
