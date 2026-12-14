//! FRED number literals (ADR 0011): digit separators and the `0x`, `0o` and
//! `0b` integers. Stage 1 works on 64-byte blocks, so every case is checked
//! at every offset to cross block boundaries.

use simd_json::OwnedValue;

fn parse(doc: &str) -> Result<OwnedValue, simd_json::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    simd_json::to_owned_value(&mut bytes)
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and checks it
/// gives the same value as the plain JSON `expected` (same node types too).
fn same_as(doc: &str, expected: &str) {
    let want = format!("{:?}", parse(expected).expect("expected JSON must parse"));
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        match parse(&shifted) {
            Ok(got) => assert_eq!(format!("{got:?}"), want, "pad={pad} doc={doc:?}"),
            Err(e) => panic!("pad={pad} doc={doc:?}: {e}"),
        }
    }
}

/// `doc` must fail at every offset.
fn invalid(doc: &str) {
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        assert!(parse(&shifted).is_err(), "pad={pad} doc={doc:?} parsed");
    }
}

#[test]
fn separators() {
    same_as("1_000_000", "1000000");
    same_as("-1_0", "-10");
    same_as("1_0.0_1", "10.01");
    same_as("1e1_0", "1e10");
    same_as("1.5E+1_0", "1.5E+10");
    same_as("0.000_1", "0.0001");
    same_as("[1_2, -3_4.5_6e-7_8]", "[12, -34.56e-78]");
    same_as("{a: 1_0, b: [2_0]}", r#"{"a": 10, "b": [20]}"#);
    same_as("1_0// c", "10");
}

#[test]
fn bases() {
    same_as(
        "[0xFF 0xff 0xDead_Beef 0x0 0x00ff]",
        "[255, 255, 3735928559, 0, 255]",
    );
    same_as("[0o755 0o0 0o1_7]", "[493, 0, 15]");
    same_as("[0b1010 0b1111_0000 0b0]", "[10, 240, 0]");
    same_as("0xFFFF_FFFF_FFFF_FFFF", "18446744073709551615");
    same_as(
        "{mode: 0o644, mask: 0xFF00FF}",
        r#"{"mode": 420, "mask": 16711935}"#,
    );
    same_as("[0x1,0x2]", "[1,2]");
}

#[test]
fn bad_separators() {
    for doc in [
        "1__0", "_1", "[1_]", "1_.5", "1._5", "1e_5", "1_e5", "0_1", "-_1", "1_e", "[1 _]",
        "[-1__0]", "1.5_", "1e5_",
    ] {
        invalid(doc);
    }
}

#[test]
fn bad_bases() {
    for doc in [
        "0X1",
        "0O7",
        "0B1",
        "0x",
        "0o",
        "0b",
        "0x_FF",
        "0xFF_",
        "0xF__F",
        "0xG",
        "0o8",
        "0b2",
        "-0xFF",
        "+0x1",
        "0x1.5",
        "0o1e2",
        "0x1p3",
        "00x1",
        "1x1",
        "0x1_0000_0000_0000_0000",
        "[0b]",
        "{a: 0x}",
    ] {
        invalid(doc);
    }
}

#[test]
fn json_numbers_keep_their_errors() {
    for doc in ["01", "-01", "1.", "1e", "-", "1a", ".5", "+1"] {
        invalid(doc);
    }
}
