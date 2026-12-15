//! FRED raw strings (ADR 0009): content between backtick fences, read as
//! is. Stage 1 works on 64-byte blocks, so every case is checked at every
//! offset to cross block boundaries, in the fence runs too.

use simd_json::{BorrowedValue, OwnedValue};

fn parse(doc: &str) -> Result<OwnedValue, simd_json::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    simd_json::to_owned_value(&mut bytes)
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and compares it
/// with the JSON document `json`.
fn same(doc: &str, json: &str) {
    let expected = parse(json).expect(json);
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        match parse(&shifted) {
            Ok(got) => assert_eq!(got, expected, "pad={pad} doc={doc:?}"),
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

/// A JSON string with the text `s`.
fn json_str(s: &str) -> String {
    let mut out = String::from("\"");
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\t' => out.push_str("\\t"),
            c => out.push(c),
        }
    }
    out + "\""
}

#[test]
fn inline() {
    same("`a`", r#""a""#);
    same("`a\"b\\n//c`", r#""a\"b\\n//c""#);
    same(
        "[`]`, `{`, `,`, `:`, `//`, `#\"x\"`]",
        r##"["]", "{", ",", ":", "//", "#\"x\""]"##,
    );
    same("``a`b``", r#""a`b""#);
    same("```a``b```", r#""a``b""#);
    same("`a\tb`", "\"a\\tb\"");
    same("[`a`,`b`]", r#"["a", "b"]"#);
    same("[`a` `b` 1]", r#"["a", "b", 1]"#);
    same("[`a` // `\n `b`]", r#"["a", "b"]"#);
    same("// `\n`a`", r#""a""#);
    same("`\u{e9}\u{1f600}`", "\"\u{e9}\u{1f600}\"");
}

#[test]
fn keys() {
    same("{`a b`: 1, c: `d`}", r#"{"a b": 1, "c": "d"}"#);
    same("{x: 1 `y z`: 2}", r#"{"x": 1, "y z": 2}"#);
    same("{a: 1 `:`: 2}", r#"{"a": 1, ":": 2}"#);
    same(
        "{a: [`]`] ``{``: {`}`: `}`}}",
        r#"{"a": ["]"], "{": {"}": "}"}}"#,
    );
}

#[test]
fn long() {
    // Content, fences and inner runs longer than a block.
    let content = "x`".repeat(70) + "x";
    same(&format!("``{content}``"), &json_str(&content));
    let fence = "`".repeat(70);
    let content = format!("a{}b{}c\"d", "`".repeat(69), "`".repeat(71));
    same(
        &format!("[{fence}{content}{fence}, 1]"),
        &format!("[{}, 1]", json_str(&content)),
    );
    let content = "\"/".repeat(80);
    same(
        &format!("{{k: `{content}` \"s\": 1}}"),
        &format!("{{\"k\": {}, \"s\": 1}}", json_str(&content)),
    );
}

#[test]
fn multiline() {
    same("`\n  a\n   b\n\n  `", "\"a\\n b\\n\"");
    same("[```\n    a\n  \n    b\n    ```]", "[\"a\\n\\nb\"]");
    same("`\r\n  a\r\n  b\r\n  `", "\"a\\nb\"");
    same("`\na\n`", "\"a\"");
    same("`\n\t\ta\n\t\t`", "\"a\"");
    same("`\n`", "\"\"");
    same("{`\n  k\n  `: 1}", r#"{"k": 1}"#);
    let lines: Vec<String> = (0..20)
        .map(|i| format!("    line {i} \"x\" // y"))
        .collect();
    let text: Vec<String> = (0..20).map(|i| format!("line {i} \"x\" // y")).collect();
    same(
        &format!("{{s: ``\n{}\n    ``, t: 1}}", lines.join("\n")),
        &format!("{{\"s\": {}, \"t\": 1}}", json_str(&text.join("\n"))),
    );
}

#[test]
fn borrowed() {
    let mut doc = b"[`a\"b`, `\n  c\n  d\n  `, \"s\"]".to_vec();
    let v = simd_json::to_borrowed_value(&mut doc).unwrap();
    let expected: Vec<BorrowedValue> = vec!["a\"b".into(), "c\nd".into(), "s".into()];
    assert_eq!(v, BorrowedValue::from(expected));
}

#[test]
fn invalid_literals() {
    invalid("``");
    invalid("[``]");
    invalid("`a");
    invalid("[`a]");
    invalid("``a`");
    invalid("`a``");
    invalid("`a\nb`");
    invalid("`a\rb`");
    invalid("`a\u{1}b`");
    invalid("`\n  a\u{1}\n  `");
    invalid("`\n  a\n b\n  `");
    invalid("`\n  a\n  b`");
    invalid("[1`a`]");
    invalid("[a`b`]");
    invalid("{a`b`: 1}");
    invalid("`a` `b`");
    invalid("`a` 1");
    invalid(&format!("`{}", "a".repeat(100)));
    invalid(&format!("{}a{}", "`".repeat(70), "`".repeat(69)));
    invalid(&"`".repeat(70));
}

// Regression (fred-rs, 2026-12-15): a quote inside a raw string made the
// scalar check of control characters in bytes literals skip a real string.
#[test]
fn quotes_inside_do_not_hide_control_characters() {
    invalid("[#\"Y\nQ==\", `\"`, \"a\tb\", `\"`]");
    same(
        "[#\"Y\nQ==\", `\"`, \"a b\", `\"`]",
        r#"[#"YQ==", "\"", "a b", "\""]"#,
    );
}
