use std::path::Path;
use std::process::Command;

pub fn command(program: &str, directory: &Path) -> Command {
    let mut command = Command::new(program);
    // Keep temporary repositories isolated from runner-injected Git configuration.
    command
        .current_dir(directory)
        .env_remove("GIT_CONFIG_COUNT")
        .env_remove("GIT_CONFIG_PARAMETERS")
        .env("GIT_CONFIG_NOSYSTEM", "1")
        .env("GIT_CONFIG_GLOBAL", directory.join("empty-config"));
    command
}

pub fn coj(directory: &Path) -> Command {
    command(env!("CARGO_BIN_EXE_coj"), directory)
}
