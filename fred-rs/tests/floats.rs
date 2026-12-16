//! FRED float keywords (ADR 0008): `inf`, `-inf` and `nan`. Stage 1 works on
//! 64-byte blocks, so every case is checked at every offset to cross block
//! boundaries.

use fred_format::{OwnedValue, json};

fn parse(doc: &str) -> Result<OwnedValue, fred_format::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes)
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and checks it
/// gives `expected`. Compared through `Debug`, where NaN equals NaN.
fn same_as(doc: &str, expected: &OwnedValue) {
    let want = format!("{expected:?}");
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

const INF: f64 = f64::INFINITY;
const NEG_INF: f64 = f64::NEG_INFINITY;
const NAN: f64 = f64::NAN;

#[test]
fn at_the_root() {
    same_as("inf", &json!(INF));
    same_as("-inf", &json!(NEG_INF));
    same_as("nan", &json!(NAN));
    same_as("nan // comment", &json!(NAN));
    same_as("-inf\n", &json!(NEG_INF));
}

#[test]
fn in_arrays() {
    same_as("[inf -inf nan 1]", &json!([INF, NEG_INF, NAN, 1u64]));
    same_as("[inf,-inf,nan]", &json!([INF, NEG_INF, NAN]));
    same_as("[nan, null, -inf, -1]", &json!([NAN, null, NEG_INF, -1]));
    same_as("[inf// c\n]", &json!([INF]));
    same_as("[[nan],[inf]]", &json!([[NAN], [INF]]));
}

#[test]
fn in_objects() {
    same_as(
        "{a: inf, b: -inf, c: nan}",
        &json!({"a": INF, "b": NEG_INF, "c": NAN}),
    );
    same_as(r#"{"a":nan}"#, &json!({"a": NAN}));
    same_as("{inf: inf, nan: nan}", &json!({"inf": INF, "nan": NAN}));
}

#[test]
fn other_spellings_are_invalid() {
    for doc in [
        "Inf",
        "Infinity",
        "NaN",
        "+inf",
        "+nan",
        "-nan",
        "--inf",
        "- inf",
        "infinity",
        "nans",
        "-infnan",
        "[1-inf]",
        "[-inf-inf]",
        "1einf",
        "[inf1]",
        "[nan.0]",
        "[in]",
        "[na]",
        "[i]",
        "{a: Inf}",
        "{a: -Infinity}",
        "{a: nanx}",
    ] {
        invalid(doc);
    }
}

#[test]
fn keyword_at_the_end_of_the_input() {
    // no padding of our own after the keyword: the parser's copy ends it
    for doc in ["inf", "nan", "-inf"] {
        assert!(parse(doc).is_ok(), "{doc}");
    }
}
