//! Optional commas (ADR 0004).

use fred_format::OwnedValue;
use fred_format::prelude::*;

fn parse(doc: &str) -> Option<OwnedValue> {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes).ok()
}

fn json(doc: &str) -> OwnedValue {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes).expect("reference JSON")
}

#[test]
fn valid() {
    let cases = [
        ("[1 2 3]", "[1,2,3]"),
        ("[1 2, 3,]", "[1,2,3]"),
        ("[1,]", "[1]"),
        ("[[] {} \"a\" true false null -1 2.5]", r#"[[],{},"a",true,false,null,-1,2.5]"#),
        ("[3[4]]", "[3,[4]]"),
        ("[[1][2]]", "[[1],[2]]"),
        ("[{}{}]", "[{},{}]"),
        ("[\"a\"\"b\"]", r#"["a","b"]"#),
        (r#"{"a":1 "b":2}"#, r#"{"a":1,"b":2}"#),
        (r#"{"a":1,"b":2,}"#, r#"{"a":1,"b":2}"#),
        (r#"{"a":{}"b":[]}"#, r#"{"a":{},"b":[]}"#),
        (r#"{"a":"x""b":"y"}"#, r#"{"a":"x","b":"y"}"#),
        (r#"[{"a":[1 2,]},]"#, r#"[{"a":[1,2]}]"#),
    ];
    for (doc, expected) in cases {
        assert_eq!(parse(doc), Some(json(expected)), "{doc}");
    }
}

#[test]
fn array_and_object_sizes() {
    // `len` in the tape must count items, not commas.
    let v = parse("[1, 2, 3,]").unwrap();
    assert_eq!(v.as_array().unwrap().len(), 3);
    let v = parse(r#"{"a":1 "b":2,}"#).unwrap();
    assert_eq!(v.as_object().unwrap().len(), 2);
}

#[test]
fn invalid() {
    let cases = [
        "[,]", "[,1]", "[1,,2]", "[1,,]", "{,}", r#"{,"a":1}"#, r#"{"a":1,,"b":2}"#,
        r#"{"a":1,,}"#, r#"{"a":,1}"#, r#"{"a" 1}"#, r#"{"a":1 2}"#, "[1true]",
        r#"[1"a"]"#, "[1 }", "[1] [2]", "1 2", "[1 2", r#"{"a":1 "b"}"#,
    ];
    for doc in cases {
        assert_eq!(parse(doc), None, "{doc}");
    }
}
