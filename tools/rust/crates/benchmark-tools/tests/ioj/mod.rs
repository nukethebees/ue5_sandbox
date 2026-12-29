use crate::cli::{Cli, Command};
use clap::Parser;

#[test]
fn level_launch_options() {
    let single = ["benchmark-tools", "ioj-simulation", "--seconds", "0.1"];
    let compare = ["benchmark-tools", "compare", "--baseline", "HEAD"];
    for command in [single, compare] {
        assert!(Cli::try_parse_from(command).is_err());
        let args = command.into_iter().chain(["--level", "level.scm"]);
        for speed in ["0", "1.5", "101"] {
            assert!(Cli::try_parse_from(args.clone().chain(["--game-speed", speed])).is_err());
        }
        let cli = Cli::try_parse_from(args.chain(["--profiling", "--game-speed", "100"])).unwrap();
        match cli.command {
            Command::IojSimulation(options) => {
                assert!(options.profiling);
                assert_eq!(options.game_speed, 100);
            }
            Command::Compare(options) => {
                assert!(options.profiling);
                assert_eq!(options.game_speed, 100);
                assert_eq!(options.seconds, 5.0);
            }
            _ => unreachable!(),
        }
    }
}

#[cfg(windows)]
#[test]
fn revision_logs_allow_silence_and_preserve_failed_process_output() {
    use crate::support::ProcessFailure;
    use std::{fs, process::Command};

    let temp = ioj_test_support::temp_dir("revision logs ");
    let silent = temp.path().join("silent");
    super::launch(
        Command::new("cmd.exe").args(["/d", "/c", "exit /b 0"]),
        Some(&silent),
    )
    .unwrap();
    for stream in ["stdout.log", "stderr.log"] {
        assert!(fs::read(silent.join(stream)).unwrap().is_empty());
    }

    let failed = temp.path().join("failed");
    let error = super::launch(
        Command::new("cmd.exe").args(["/d", "/c", "echo output&echo diagnostic 1>&2&exit /b 17"]),
        Some(&failed),
    )
    .unwrap_err();
    assert_eq!(error.downcast_ref::<ProcessFailure>().unwrap().0, 17);
    assert_eq!(
        fs::read_to_string(failed.join("stdout.log"))
            .unwrap()
            .trim(),
        "output"
    );
    assert_eq!(
        fs::read_to_string(failed.join("stderr.log"))
            .unwrap()
            .trim(),
        "diagnostic"
    );
}
