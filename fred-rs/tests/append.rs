//! FRED append streams (ADR 0006): a root array or object extended with
//! `*`. Stage 1 works on 64-byte blocks, so every case is checked at every
//! offset to cross block boundaries.

use fred_format::{BorrowedValue, ErrorType, OwnedValue, prelude::*};

fn parse(doc: &str) -> Result<OwnedValue, fred_format::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes)
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and compares it
/// with the document `plain`, which has no appends.
fn same(doc: &str, plain: &str) {
    let expected = parse(plain).expect(plain);
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        match parse(&shifted) {
            Ok(got) => assert_eq!(got, expected, "pad={pad} doc={doc:?}"),
            Err(e) => panic!("pad={pad} doc={doc:?}: {e}"),
        }
        let mut bytes = shifted.into_bytes();
        let borrowed: BorrowedValue = fred_format::to_borrowed_value(&mut bytes).unwrap();
        assert_eq!(
            OwnedValue::from(borrowed),
            expected,
            "pad={pad} doc={doc:?}"
        );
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
fn arrays() {
    same("[] * 1", "[1]");
    same("[]*1*2", "[1, 2]");
    same("[1 2]*3*4", "[1, 2, 3, 4]");
    same("[1, 2,] * 3", "[1, 2, 3]");
    same(
        "[]*true*false*null*\"s\"*`r`",
        "[true, false, null, 's', `r`]".replace('\'', "\"").as_str(),
    );
    same("[] * [1 [2]] * {a: [3]} * []", "[[1, [2]], {a: [3]}, []]");
    same("[[1]] * 2", "[[1], 2]");
    same("[]\n* -1.5 // c\n// * 2\n* inf", "[-1.5, inf]");
    same(
        "[] * 2026-12-15 * 12:30:00 * 2026-12-15T12:30:00Z * #\"AQI=\" * 0x1F",
        "[2026-12-15, 12:30:00, 2026-12-15T12:30:00Z, #\"AQI=\", 0x1F]",
    );
    same(
        "[a 1] * b (x=1) [2] * .c * d e 3",
        "[a 1, b (x=1) [2], .c, d e 3]",
    );
    same("[a 1] * t 12:30:00 * 2", "[a 1, t 12:30:00, 2]");
    same("[\"*\"] * \"* 1\" * `*`", "[\"*\", \"* 1\", `*`]");
}

#[test]
fn objects() {
    same("{} * a: 1", "{a: 1}");
    same("{}*a:1*\"b\":2*`c d`:3", "{a: 1, b: 2, \"c d\": 3}");
    same(
        "{a: 1} * b: {c: 1, d: [2]} * e: []",
        "{a: 1, b: {c: 1, d: [2]}, e: []}",
    );
    same("{a: 1} * a: 2 * a: 3", "{a: 3}");
    same(
        "{} * a: 12:30:00 * b: 12:30:15 * c: 2026-12-15T12:30:00Z",
        "{a: 12:30:00, b: 12:30:15, c: 2026-12-15T12:30:00Z}",
    );
    same(
        "{} * a: x 1 * b: .y * c: z (k=1) {d: 2}",
        "{a: x 1, b: .y, c: z (k=1) {d: 2}}",
    );
    same("{} * true: true * null: null", "{true: true, null: null}");
}

/// Regression (fred-rs, 2026-12-15): `get` of the tape object returned the
/// first of the repeated members, so a stream read as its oldest values.
#[test]
fn last_member_wins_in_the_tape() {
    for doc in ["{\"a\": 1, \"a\": 2}", "{a: 1} * b: 0 * a: 2"] {
        let mut bytes = doc.as_bytes().to_vec();
        let tape = fred_format::to_tape(&mut bytes).unwrap();
        let object = tape.as_value().as_object().unwrap();
        assert_eq!(object.get("a").and_then(|v| v.as_u64()), Some(2), "{doc}");
    }
}

/// Regression (fred-rs, 2026-12-16): a serde struct failed with `duplicate
/// field` on a key repeated by an append. Keys repeated inside the object
/// are still an error, as in `serde_json`.
#[cfg(feature = "serde_impl")]
#[test]
fn structs_take_the_last_append() {
    #[derive(serde::Deserialize, Debug, PartialEq)]
    struct S {
        a: Vec<u8>,
        b: Option<u8>,
    }
    fn read(doc: &str) -> fred_format::Result<S> {
        fred_format::from_slice(&mut doc.as_bytes().to_vec())
    }
    for (doc, a, b) in [
        ("{a: [1]} * a: [2, 3]", vec![2, 3], None),
        ("{} * a: [1] * b: 1 * a: [] * b: 2", vec![], Some(2)),
        ("{a: [1], b: 1} * b: null * a: [4]", vec![4], None),
        ("{a: [1], a: [2], b: 1} * a: [3]", vec![3], Some(1)),
        ("{a: [1]} * b: 5", vec![1], Some(5)),
    ] {
        assert_eq!(read(doc).unwrap(), S { a, b }, "{doc}");
    }
    // `a` is written twice, whatever the appends do to `b`
    for doc in ["{a: [1], a: [2]}", "{a: [1], a: [2]} * b: 1 * b: 2"] {
        let e = read(doc).unwrap_err().to_string();
        assert!(e.contains("duplicate field `a`"), "{doc}: {e}");
    }
}

/// An appended member takes the place of the first one with its key.
#[test]
fn overridden_members_leave_the_tape() {
    let mut doc = b"{a: 1, b: [1 {c: 2}], d: x 1} * b: 2 * e: 3 * b: {f: [4]}".to_vec();
    let tape = fred_format::to_tape(&mut doc).unwrap();
    let mut plain = b"{a: 1, b: {f: [4]}, d: x 1, e: 3}".to_vec();
    assert_eq!(tape.0, fred_format::to_tape(&mut plain).unwrap().0);
}

/// The JSON instance stops at the first `*`, with escapes already read.
#[test]
fn escapes_before_and_after() {
    same(
        r#"["a\nb"] * "cA" * {"\t": "\\"}"#,
        r#"["a\nb", "cA", {"\t": "\\"}]"#,
    );
}

/// The file is a valid document after every append.
#[test]
fn long_stream() {
    let (mut list, mut object) = (String::from("[]"), String::from("{}"));
    for i in 0..500 {
        list.push_str(&format!("\n* {{level: \"info\", n: {i}}}"));
        object.push_str(&format!("\n* k{i}: [{i}]"));
        let (OwnedValue::Array(l), OwnedValue::Object(o)) =
            (parse(&list).unwrap(), parse(&object).unwrap())
        else {
            panic!("wrong root type");
        };
        assert_eq!((l.len(), o.len()), (i + 1, i + 1));
    }
}

/// An appended item is as deep as an item written inside the root.
#[test]
fn depth_limit() {
    let nested = |n: usize| format!("{}{}", "[".repeat(n), "]".repeat(n));
    for n in 1..2000 {
        let inside = parse(&format!("[{}]", nested(n))).is_ok();
        let appended = parse(&format!("[] * {}", nested(n))).is_ok();
        assert_eq!(inside, appended, "{n}");
        if !inside {
            return;
        }
    }
    panic!("no depth limit");
}

#[test]
fn invalid_appends() {
    for doc in [
        "*",
        "* 1",
        "[] *",
        "{} *",
        "[] * * 1",
        "[] * ]",
        "[] * ,",
        "[] * 1,",
        "[] * 1 2",
        "[] * 1, * 2",
        "[], * 1",
        "[] 1",
        "[] * 1 ]",
        "[] * a: 1",
        "[] * a",
        "[] * )",
        "[] * (",
        "[] * :30",
        "[] * 1:30",
        "[[1] * 2]",
        "[1 * 2]",
        "{a: [] * 1}",
        "{a: 1 * b: 2}",
        "1 * 2",
        "\"a\" * 1",
        "`a` * 1",
        "a [1] * 2",
        ".a * 1",
        "a (x=1 * y=2) 1",
        "{} * 1",
        "{} * a",
        "{} * a:",
        "{} * }",
        "{} * \"a\" 1",
        "{} * a=1",
        "{} * a: 1,",
        "{} * a: 1 b: 2",
        "{} * a: 1 }",
        "{} * a: 1 )",
        "{a*: 1}",
    ] {
        invalid(doc);
    }
}

/// Without a `*`, data after the root keeps the JSON error.
#[test]
fn json_errors_stay() {
    for (doc, close) in [("[1] 2", ']'), ("{} {}", '}'), ("[1], 2", ']')] {
        let e = parse(doc).unwrap_err();
        assert_eq!(e.error(), &ErrorType::InternalError, "{doc}");
        assert_eq!(e.character(), Some(close), "{doc}");
    }
}
