use super::{disable, disable_in_contents};
use std::fs;

#[test]
fn edits_only_enabled_values_in_live_coding_sections() {
    for (input, expected) in [
        (
            "[Other]\r\nbEnabled=True\r\n\r\n[/Script/LiveCoding.LiveCodingSettings]\r\nbEnabled = True ; keep\r\nbPreloadProjectModules=True\r\n\r\n[After]\r\nValue=Keep\r\n",
            Some(
                "[Other]\r\nbEnabled=True\r\n\r\n[/Script/LiveCoding.LiveCodingSettings]\r\nbEnabled = False ; keep\r\nbPreloadProjectModules=True\r\n\r\n[After]\r\nValue=Keep\r\n",
            ),
        ),
        (
            "[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=True#keep\nOther=Value\n",
            Some("[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=False#keep\nOther=Value\n"),
        ),
        (
            "[Other]\r\nbEnabled=True\n[/script/livecoding.livecodingsettings]\rbEnabled = tRuE ; keep\r\n[After]\nValue=Keep",
            Some(
                "[Other]\r\nbEnabled=True\n[/script/livecoding.livecodingsettings]\rbEnabled = False ; keep\r\n[After]\nValue=Keep",
            ),
        ),
        (
            "[/SCRIPT/LIVECODING.LIVECODINGSETTINGS]\nBENABLED=True\n",
            Some("[/SCRIPT/LIVECODING.LIVECODINGSETTINGS]\nBENABLED=False\n"),
        ),
        (
            "[/Script/LiveCoding.LiveCodingSettings]\nbEnabledExtra=True\nnotbEnabled=True\nbEnabled=True\n",
            Some(
                "[/Script/LiveCoding.LiveCodingSettings]\nbEnabledExtra=True\nnotbEnabled=True\nbEnabled=False\n",
            ),
        ),
        (
            "[/Script/LiveCoding.LiveCodingSettings]\nOther=Value\n",
            None,
        ),
        (
            "[First]\nbEnabled=True\n[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=True\n[Second]\nbEnabled=True\n[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=True\n",
            Some(
                "[First]\nbEnabled=True\n[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=False\n[Second]\nbEnabled=True\n[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=False\n",
            ),
        ),
    ] {
        assert_eq!(disable_in_contents(input).as_deref(), expected, "{input:?}");
    }
}

#[test]
fn does_not_rewrite_already_disabled_file() {
    let directory = ioj_test_support::temp_dir("coj live coding ");
    let path = directory.path().join("Settings.ini");
    let input =
        b"[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=False\n[Other]\nbEnabled=True\n";
    fs::write(&path, input).unwrap();

    assert!(!disable(&path).unwrap());
    assert_eq!(fs::read(path).unwrap().as_slice(), input.as_slice());
}

fn assert_file_edit(input: &[u8], expected: &[u8]) {
    let directory = ioj_test_support::temp_dir("coj live coding ");
    let path = directory.path().join("Settings.ini");
    fs::write(&path, input).unwrap();

    assert!(disable(&path).unwrap());
    assert_eq!(fs::read(path).unwrap().as_slice(), expected);
}

#[test]
fn preserves_utf16_little_endian_bom_and_non_ascii_text() {
    let utf16_le = |text: &str| {
        text.encode_utf16()
            .flat_map(u16::to_le_bytes)
            .collect::<Vec<_>>()
    };
    assert_file_edit(
        &utf16_le(
            "\u{feff}[/Script/LiveCoding.LiveCodingSettings]\r\nbEnabled=True\r\nName=Ångström\r\n",
        ),
        &utf16_le(
            "\u{feff}[/Script/LiveCoding.LiveCodingSettings]\r\nbEnabled=False\r\nName=Ångström\r\n",
        ),
    );
}

#[test]
fn preserves_utf8_bom() {
    assert_file_edit(
        b"\xef\xbb\xbf[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=True\n",
        b"\xef\xbb\xbf[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=False\n",
    );
}

#[test]
fn preserves_utf32_little_endian_bom() {
    let utf32_le = |text: &str| {
        text.chars()
            .map(u32::from)
            .flat_map(u32::to_le_bytes)
            .collect::<Vec<_>>()
    };
    assert_file_edit(
        &utf32_le("\u{feff}[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=True\nName=星\n"),
        &utf32_le("\u{feff}[/Script/LiveCoding.LiveCodingSettings]\nbEnabled=False\nName=星\n"),
    );
}

#[test]
fn does_not_create_missing_settings_file() {
    let directory = ioj_test_support::temp_dir("coj live coding ");
    let path = directory.path().join("Missing.ini");

    assert!(!disable(&path).unwrap());
    assert!(!path.exists());
}
