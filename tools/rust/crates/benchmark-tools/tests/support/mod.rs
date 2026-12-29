use super::*;
#[test]
fn csv_quotes() {
    assert_eq!(
        parse_csv_row("one,\"two,three\",\"say \"\"hello\"\"\"").unwrap(),
        ["one", "two,three", "say \"hello\""]
    );
    assert!(parse_csv_row("\"unclosed").is_err());
}
