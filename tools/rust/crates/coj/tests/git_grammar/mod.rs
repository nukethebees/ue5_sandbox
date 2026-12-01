use super::parse;
use std::ffi::OsString;

fn parse_error(args: &[&str]) -> clap::Error {
    let arguments = args.iter().copied().map(OsString::from).collect::<Vec<_>>();
    parse(&arguments)
        .err()
        .unwrap_or_else(|| panic!("accepted {args:?}"))
}

#[test]
fn grammar_rejects_unsupported_commands_and_options() {
    let invalid_arguments: &[&[&str]] = &[
        &["update-ref", "refs/heads/dev", "HEAD"],
        &["bisect", "reset", "master"],
        &["checkout", "feature"],
        &["fetch"],
        &["log"],
        &["unknown"],
        &["status", "--porcelain"],
        &["switch", "--force-crea=master"],
        &["branch", "--mov", "feature", "master"],
        &["rebase", "--roo"],
        &["rebase", "--update-ref", "dev"],
        &["rebase", "--update-refs", "dev"],
        &["rebase", "--rebase-merges", "dev"],
        &["rebase", "dev", "feature"],
        &["rebase", "--continue", "dev"],
        &["rebase", "--onto", "dev", "--abort"],
        &["switch", "-C", "feature"],
        &["switch", "--track", "origin/feature"],
        &["branch", "-f", "feature", "dev"],
        &["branch", "-m", "old", "new"],
        &["worktree", "move", "a", "b"],
        &["worktree", "add", "child", "dev"],
        &["worktree", "add", "-b", "child", "../outside", "dev"],
        &["worktree", "add", "-b", "child", "--path", "outside"],
        &["worktree", "prune"],
        &["worktree", "remove", "--force", "child"],
        &["clean", "-fx"],
        &["clean", "-nd"],
        &["commit", "-a", "-m", "message"],
        &["commit", "--author", "someone"],
        &["add", "--unknown"],
        &["stash"],
        &["reset", "--hard", "--soft", "dev"],
        &["merge", "--abort", "--continue"],
        &["-C", ".", "status"],
        &["--git-dir=.git", "status"],
        &["--work-tree=.", "status"],
        &["-c", "key=value", "status"],
    ];
    for args in invalid_arguments {
        let error = parse_error(args);
        assert_eq!(error.exit_code(), 2, "{args:?}: {error}");
        assert!(error.to_string().contains("--help"), "{args:?}: {error}");
    }

    for command in [
        "status",
        "add",
        "commit",
        "restore",
        "reset",
        "clean",
        "rm",
        "mv",
        "switch",
        "branch",
        "merge",
        "rebase",
        "cherry-pick",
        "revert",
        "worktree",
    ] {
        let error = parse_error(&[command, "--unsupported-option"]);
        assert_eq!(error.exit_code(), 2, "{command}: {error}");
    }

    let help_arguments: &[&[&str]] = &[
        &["--help"],
        &["rebase", "--help"],
        &["switch", "--help"],
        &["worktree", "--help"],
    ];
    for args in help_arguments {
        let error = parse_error(args);
        assert_eq!(
            error.kind(),
            clap::error::ErrorKind::DisplayHelp,
            "{args:?}"
        );
        assert!(error.to_string().contains("Usage:"), "{args:?}: {error}");
    }
}
