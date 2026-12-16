//! FRED temporal literals (ADR 0007): dates, local times, local date-times
//! and offset date-times. Stage 1 works on 64-byte blocks and marks the `:`
//! inside a time as structural, so every case is checked at every offset to
//! cross block boundaries.

use fred_format::OwnedValue;
use fred_format::prelude::*;

fn parse(doc: &str) -> Result<OwnedValue, fred_format::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes)
}

/// A compact text of `v`: temporal values in RFC 3339, arrays as
/// `[a b]`, objects as `{k: v}` in input order.
fn render(v: &OwnedValue) -> String {
    match v {
        OwnedValue::Array(a) => {
            let items: Vec<_> = a.iter().map(render).collect();
            format!("[{}]", items.join(" "))
        }
        OwnedValue::Object(o) => {
            let items: Vec<_> = o
                .iter()
                .map(|(k, v)| format!("{k}: {}", render(v)))
                .collect();
            format!("{{{}}}", items.join(", "))
        }
        v => {
            let kind = match v.value_type() {
                ValueType::Custom(kind) => kind,
                _ => "json",
            };
            format!("{kind}:{v}")
        }
    }
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and checks it
/// renders as `expected`.
fn renders_as(doc: &str, expected: &str) {
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        match parse(&shifted) {
            Ok(got) => assert_eq!(render(&got), expected, "pad={pad} doc={doc:?}"),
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
fn root() {
    renders_as("1989-10-14", "date:1989-10-14");
    renders_as("14:35:54", "time:14:35:54");
    renders_as("14:35:54.830", "time:14:35:54.83");
    renders_as("1989-10-14T14:35:54", "datetime:1989-10-14T14:35:54");
    renders_as("1989-10-14t14:35:54.5z", "datetime:1989-10-14T14:35:54.5Z");
    renders_as(
        "1989-10-14T14:35:54-03:00",
        "datetime:1989-10-14T14:35:54-03:00",
    );
    renders_as("1989-10-14 ", "date:1989-10-14");
    renders_as("14:35:54// c", "time:14:35:54");
}

#[test]
fn in_arrays() {
    renders_as(
        "[1989-10-14 14:35:54 1989-10-14T14:35:54+05:30]",
        "[date:1989-10-14 time:14:35:54 datetime:1989-10-14T14:35:54+05:30]",
    );
    renders_as(
        "[14:35:54,12:00:00.1,1]",
        "[time:14:35:54 time:12:00:00.1 json:1]",
    );
    renders_as("[1 14:35:54 2]", "[json:1 time:14:35:54 json:2]");
    renders_as(
        "[[14:35:54] 2000-01-01]",
        "[[time:14:35:54] date:2000-01-01]",
    );
    renders_as("[14:35:54// c\n]", "[time:14:35:54]");
}

#[test]
fn in_objects() {
    renders_as(
        r#"{born: 1989-10-14, at:12:30:00 "until":2026-12-11T03:00:00Z}"#,
        "{born: date:1989-10-14, at: time:12:30:00, until: datetime:2026-12-11T03:00:00Z}",
    );
    renders_as(
        "{a: 12:30:00 b: 1 c: 23:59:60}",
        "{a: time:12:30:00, b: json:1, c: time:23:59:60}",
    );
    renders_as("{a: {b: 00:00:00}}", "{a: {b: time:00:00:00}}");
}

#[test]
fn fractions() {
    renders_as("12:00:00.123456789", "time:12:00:00.123456789");
    // Digits past the nanosecond are truncated.
    renders_as("12:00:00.1234567899", "time:12:00:00.123456789");
    renders_as("12:00:00.000", "time:12:00:00");
}

#[test]
fn invalid_literals() {
    for doc in [
        "1900-02-29",
        "2023-02-29",
        "2026-12-00",
        "2026-13-01",
        "2023-02-30",
        "12026-01-01",
        "-2026-01-01",
        "89-10-14",
        "2026-1-01",
        "[2026-12]",
        "12:00:",
        "12:00:00.",
        "24:00:00",
        "12:60:00",
        "12:00:61",
        "14:35",
        "[14:35]",
        "{a: 14:35}",
        "14:35:54Z",
        "2000-01-01T00:00:00+24:00",
        "2000-01-01T00:00:00+0300",
        "2000-01-01T00:00:00+03",
        "2026-12-11 03:00:00Z",
        "1989-10-14_14:35:54",
        "[1989-10-14\"a\"]",
        "{1989-10-14: 1}",
        "[1 :2]",
        "[1, :2]",
        "[:]",
        "{a: 1 :}",
        "{a: 12 :30:00}",
        "1:00:00",
        "1989-10-14T",
        "1989-10-14T1:00:00",
    ] {
        invalid(doc);
    }
}
