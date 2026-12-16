//! FRED bytes literals (ADR 0007): `#"..."` with base64 content. Stage 1
//! works on 64-byte blocks, so every case is checked at every offset to
//! cross block boundaries.

use fred_format::{BorrowedValue, OwnedValue};

fn parse(doc: &str) -> Result<OwnedValue, fred_format::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes)
}

/// The byte strings of `v`, in document order.
fn byte_strings(v: &OwnedValue, out: &mut Vec<Vec<u8>>) {
    match v {
        OwnedValue::Bytes(b) => out.push(b.to_vec()),
        OwnedValue::Array(a) => a.iter().for_each(|v| byte_strings(v, out)),
        OwnedValue::Object(o) => o.values().for_each(|v| byte_strings(v, out)),
        _ => {}
    }
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and checks its
/// byte strings.
fn decodes_to(doc: &str, expected: &[&[u8]]) {
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        match parse(&shifted) {
            Ok(got) => {
                let mut found = Vec::new();
                byte_strings(&got, &mut found);
                assert_eq!(found, expected, "pad={pad} doc={doc:?}");
            }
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
fn literals() {
    decodes_to(r#"#"aGVsbG8=""#, &[b"hello"]);
    decodes_to(r#"#"aGVsbG8""#, &[b"hello"]);
    decodes_to(r#"#"""#, &[b""]);
    decodes_to(r#"#"+/+/""#, &[b"\xfb\xff\xbf"]);
    decodes_to(r#"#"YR==""#, &[b"a"]);
    decodes_to(
        r#"[#"YQ==" #"YWI=" #"YWJj" #"YQ" #"YWI"]"#,
        &[b"a", b"ab", b"abc", b"a", b"ab"],
    );
    decodes_to(r#"[#"YQ==",1,#"YWI="]"#, &[b"a", b"ab"]);
    decodes_to(r#"{a: #"YQ==", "b": [#"YWI="]}"#, &[b"a", b"ab"]);
    decodes_to(r#"#"YQ==" // c"#, &[b"a"]);
    // Glued, like strings.
    decodes_to(r##"[#"YQ=="#"YWI="]"##, &[b"a", b"ab"]);
}

#[test]
fn whitespace_inside() {
    decodes_to("#\" Y Q\t=\r\n= \"", &[b"a"]);
    decodes_to("{blob: #\"\n  aGVs\n  bG8=\n\"}", &[b"hello"]);
    // A long blob wraps across blocks.
    let text = "AAAA".repeat(40);
    let wrapped: Vec<&str> = (0..40).map(|i| &text[i * 4..i * 4 + 4]).collect();
    decodes_to(
        &format!("[#\"{}\" \"x\"]", wrapped.join("\n")),
        &[&[0u8; 120]],
    );
}

#[test]
fn borrowed() {
    let mut doc = br#"[#"aGVsbG8=", "s"]"#.to_vec();
    let v = fred_format::to_borrowed_value(&mut doc).unwrap();
    let BorrowedValue::Array(a) = v else {
        panic!("not an array")
    };
    assert!(matches!(&a[0], BorrowedValue::Bytes(b) if b.as_ref().as_ref() == b"hello"));
    assert_eq!(a[1], "s");
}

#[test]
fn invalid_literals() {
    for doc in [
        r#"#"aGVsb""#,
        r#"#"aGk\n""#,
        r#"#"YQ===""#,
        "#\"\u{e9}\"",
        r#"#"==""#,
        r#"#"YQ==YQ==""#,
        r#"#"YQ=""#,
        r#"# "aGk=""#,
        r#"#"YQ=="#,
        r#"#"a-b_""#,
        r#"{#"YQ==": 1}"#,
        r#"[#]"#,
        r#"#"#,
    ] {
        invalid(doc);
    }
}

#[test]
fn control_characters_stay_errors_in_strings() {
    for doc in [
        "\"a\nb\"",
        "[#\"YQ==\" \"a\tb\"]",
        "[\"a\tb\" #\"YQ==\"]",
        "{\"#\": \"\n\"}",
        "#\"YQ\u{1}==\"",
        "[1 / 2 #\"Y\nQ==\"]",
    ] {
        invalid(doc);
    }
}
