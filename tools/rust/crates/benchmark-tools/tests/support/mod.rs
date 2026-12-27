use super::*;
#[test]
fn json_noise() {
    assert_eq!(
        parse_json_lines("noise\n {\"ok\":1}\nmore").unwrap().len(),
        1
    );
    assert!(parse_json_lines("{broken").is_err());
}
