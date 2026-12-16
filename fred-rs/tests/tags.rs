//! FRED tags (ADR 0005): a name before a value, with optional metadata in
//! parentheses. Stage 1 works on 64-byte blocks, so every case is checked
//! at every offset to cross block boundaries.

use fred_format::{BorrowedValue, OwnedValue, owned::Object};

fn parse(doc: &str) -> Result<OwnedValue, fred_format::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes)
}

/// Tagged values as the envelope of the FRED suite (`{"$tag", "$meta",
/// "$value"}`), to compare them with JSON.
fn envelope(v: OwnedValue) -> OwnedValue {
    match v {
        OwnedValue::Tagged(t) => {
            let mut obj = Object::new();
            obj.insert("$tag".into(), OwnedValue::from(t.name.as_str()));
            if let Some(meta) = t.meta.as_object() {
                obj.insert("$meta".into(), envelope(OwnedValue::from(meta.clone())));
            }
            obj.insert("$value".into(), envelope(t.value));
            OwnedValue::from(obj)
        }
        OwnedValue::Array(a) => OwnedValue::from(a.into_iter().map(envelope).collect::<Vec<_>>()),
        OwnedValue::Object(o) => OwnedValue::from(
            o.into_iter()
                .map(|(k, v)| (k, envelope(v)))
                .collect::<Object>(),
        ),
        v => v,
    }
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and compares it
/// with the document `json` (FRED without tags), through the owned and
/// borrowed values.
fn same(doc: &str, json: &str) {
    let expected = parse(json).expect(json);
    assert!(!format!("{expected:?}").contains("Tagged"), "{json}");
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        match parse(&shifted) {
            Ok(got) => assert_eq!(envelope(got), expected, "pad={pad} doc={doc:?}"),
            Err(e) => panic!("pad={pad} doc={doc:?}: {e}"),
        }
        let mut bytes = shifted.as_bytes().to_vec();
        let borrowed: BorrowedValue = fred_format::to_borrowed_value(&mut bytes)
            .unwrap_or_else(|e| panic!("pad={pad} doc={doc:?}: {e}"));
        assert_eq!(
            envelope(OwnedValue::from(borrowed)),
            expected,
            "borrowed pad={pad} doc={doc:?}"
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

fn tag(name: &str, value: &str) -> String {
    format!(r#"{{"$tag": "{name}", "$value": {value}}}"#)
}

fn tag_meta(name: &str, meta: &str, value: &str) -> String {
    format!(r#"{{"$tag": "{name}", "$meta": {meta}, "$value": {value}}}"#)
}

#[test]
fn root() {
    same("a 1", &tag("a", "1"));
    same("a\"s\"", &tag("a", r#""s""#));
    same("a b c 1", &tag("a", &tag("b", &tag("c", "1"))));
    same(".None", &tag("None", "null"));
    same(".a.b", &tag("a.b", "null"));
    same("a [1, 2]", &tag("a", "[1, 2]"));
    same("a {x: 1}", &tag("a", r#"{"x": 1}"#));
    same("x(y=1)2", &tag_meta("x", r#"{"y": 1}"#, "2"));
    same("re`\\d+`", &tag("re", r#""\\d+""#));
    same("a #\"AQI=\"", &tag("a", "#\"AQI=\""));
}

#[test]
fn in_arrays() {
    same(
        "[a 1, b 2]",
        &format!("[{}, {}]", tag("a", "1"), tag("b", "2")),
    );
    same(
        "[a 1 b 2]",
        &format!("[{}, {}]", tag("a", "1"), tag("b", "2")),
    );
    same(
        "[.x, .y]",
        &format!("[{}, {}]", tag("x", "null"), tag("y", "null")),
    );
    same("[.Some 3]", &format!("[{}, 3]", tag("Some", "null")));
    same(
        "[.x .y]",
        &format!("[{}, {}]", tag("x", "null"), tag("y", "null")),
    );
    same(
        "[infinity 1 nancy 2 info 3]",
        &format!(
            "[{}, {}, {}]",
            tag("infinity", "1"),
            tag("nancy", "2"),
            tag("info", "3")
        ),
    );
    same(
        "[a [b 1], 2]",
        &format!("[{}, 2]", tag("a", &format!("[{}]", tag("b", "1")))),
    );
    same("[a b 1, 2,]", &format!("[{}, 2]", tag("a", &tag("b", "1"))));
    same("[t 12:30:00]", &format!("[{}]", tag("t", "12:30:00")));
}

#[test]
fn in_objects() {
    same("{x: a 1}", &format!(r#"{{"x": {}}}"#, tag("a", "1")));
    same(
        "{x: a 1, y: 2}",
        &format!(r#"{{"x": {}, "y": 2}}"#, tag("a", "1")),
    );
    same(
        "{x: .n y: 2,}",
        &format!(r#"{{"x": {}, "y": 2}}"#, tag("n", "null")),
    );
    same(
        "{x: a {y: b 1}}",
        &format!(
            r#"{{"x": {}}}"#,
            tag("a", &format!(r#"{{"y": {}}}"#, tag("b", "1")))
        ),
    );
}

#[test]
fn metadata() {
    same("a() 1", &tag("a", "1"));
    same("a (x=1, y=2) 3", &tag_meta("a", r#"{"x": 1, "y": 2}"#, "3"));
    same("a (x=1 y=2,) 3", &tag_meta("a", r#"{"x": 1, "y": 2}"#, "3"));
    same("a (x=1 x=2) 3", &tag_meta("a", r#"{"x": 2}"#, "3"));
    same(
        r#"a ("k"=1 true=2) 3"#,
        &tag_meta("a", r#"{"k": 1, "true": 2}"#, "3"),
    );
    same(".a(x=1)", &tag_meta("a", r#"{"x": 1}"#, "null"));
    same("a (x={y: 1}) 1", &tag_meta("a", r#"{"x": {"y": 1}}"#, "1"));
    same(
        "a (x=b(y=c 1) 2) 3",
        &tag_meta(
            "a",
            &format!(
                r#"{{"x": {}}}"#,
                tag_meta("b", &format!(r#"{{"y": {}}}"#, tag("c", "1")), "2")
            ),
            "3",
        ),
    );
    same("a (x=inf) 1", &tag_meta("a", r#"{"x": inf}"#, "1"));
    same(
        "{k: a (x=1) {y: 2}}",
        &format!(
            r#"{{"k": {}}}"#,
            tag_meta("a", r#"{"x": 1}"#, r#"{"y": 2}"#)
        ),
    );
    let long = "a".repeat(100);
    same(
        &format!("[{long} ({long}=1) 2]"),
        &format!("[{}]", tag_meta(&long, &format!(r#"{{"{long}": 1}}"#), "2")),
    );
}

#[test]
fn keywords_stay_keywords() {
    for k in ["true", "false", "null", "inf", "-inf"] {
        same(&format!("[{k}]"), &format!("[{k}]"));
        same(&format!("{{x: {k}}}"), &format!("{{\"x\": {k}}}"));
    }
    assert!(parse("[nan]").is_ok());
    invalid("true\"a\"");
    invalid("[true\"a\"]");
    invalid("{x: false\"a\"}");
    invalid("null 1");
    invalid("[null(x=1) 1]");
    invalid("[nan(x=1) 1]");
    same("[true \"a\"]", "[true, \"a\"]");
    same("[inf 1]", "[inf, 1]");
}

#[test]
fn invalid_tags() {
    invalid("a");
    invalid("[a]");
    invalid("[a, 1]");
    invalid("a, 1");
    invalid("{x: a}");
    invalid("a (x: 1) 1");
    invalid("a (x=1) (y=2) 1");
    invalid("a (x=1");
    invalid("a (x=1} 1");
    invalid("a {x=1}");
    invalid("a (x=1)");
    invalid(".5");
    invalid("..x");
    invalid(". Warn");
    invalid(".Some 3");
    invalid("{a: .x 1}");
    invalid("{x 1: 2}");
    invalid("a 1 2");
    invalid("[a 1 2 b]");
    invalid("[a )]");
    invalid("[1)]");
    invalid("{x: 1)");
    invalid("(x=1)");
    invalid("[a=1]");
}

#[test]
fn json_errors_stay() {
    // the JSON instance hands these to the FRED instance, which must not
    // change the error a JSON document gets
    assert_eq!(
        parse("[tru]").unwrap_err().error(),
        &fred_format::ErrorType::ExpectedTrue
    );
}
