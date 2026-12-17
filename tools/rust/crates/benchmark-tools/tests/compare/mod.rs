use super::*;

#[test]
fn rejects_a_changed_workload_even_when_the_entry_script_is_unchanged() {
    let a = ioj_test_support::temp_dir("fighter baseline");
    let b = ioj_test_support::temp_dir("fighter candidate");
    for root in [a.path(), b.path()] {
        write_text(
            &root.join("level.scm"),
            "(import \"swarm.scm\" make-fighter-benchmark)",
        )
        .unwrap();
        write_text(&root.join("swarm.scm"), "original").unwrap();
    }
    write_text(&b.path().join("swarm.scm"), "changed").unwrap();
    assert!(matching_script_hash(a.path(), b.path(), "level.scm").is_ok());
    assert!(matching_script_hash(a.path(), b.path(), "swarm.scm").is_err());
}
