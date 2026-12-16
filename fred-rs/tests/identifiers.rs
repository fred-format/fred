//! FRED identifiers (ADR 0003): unquoted keys, defined by exclusion. Stage 1
//! works on 64-byte blocks, so every case is checked at every offset to cross
//! block boundaries.

use fred_format::OwnedValue;

fn parse(doc: &str) -> Result<OwnedValue, fred_format::Error> {
    let mut bytes = doc.as_bytes().to_vec();
    fred_format::to_owned_value(&mut bytes)
}

/// Parses `doc` shifted by 0..=130 bytes of leading spaces and checks it
/// gives the same value as `expected` (plain JSON).
fn same_as(doc: &str, expected: &str) {
    let want = parse(expected).expect("expected JSON must parse");
    for pad in 0..=130 {
        let shifted = format!("{}{doc}", " ".repeat(pad));
        match parse(&shifted) {
            Ok(got) => assert_eq!(got, want, "pad={pad} doc={doc:?}"),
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
fn unquoted_keys() {
    same_as("{a: 1}", r#"{"a":1}"#);
    same_as("{a:1}", r#"{"a":1}"#);
    same_as("{ a : 1 , b : 2 }", r#"{"a":1,"b":2}"#);
    same_as("{a: 1 b: 2}", r#"{"a":1,"b":2}"#);
    same_as("{a: 1, b: 2,}", r#"{"a":1,"b":2}"#);
    same_as(
        r#"{a: 1, "b": 2, c: {d: [1]}}"#,
        r#"{"a":1,"b":2,"c":{"d":[1]}}"#,
    );
    same_as("[{a: 1}, {b: {c: true}}]", r#"[{"a":1},{"b":{"c":true}}]"#);
}

#[test]
fn keywords_and_their_prefixes_are_keys() {
    same_as(
        "{true: 1, false: 2, null: 3, inf: 4, nan: 5}",
        r#"{"true":1,"false":2,"null":3,"inf":4,"nan":5}"#,
    );
    same_as("{nullable: 1, trueish: 2}", r#"{"nullable":1,"trueish":2}"#);
}

#[test]
fn characters_after_the_first() {
    same_as(
        "{my-key: 1, geo.point: 2, x@y: 3, a1: 4, b+c: 5, d#e: 6}",
        r#"{"my-key":1,"geo.point":2,"x@y":3,"a1":4,"b+c":5,"d#e":6}"#,
    );
    same_as("{@id: 1, _x: 2}", r#"{"@id":1,"_x":2}"#);
}

#[test]
fn non_ascii() {
    same_as(
        "{ação: 1, 名前: 2, über: 3, dûr: 4}",
        r#"{"ação":1,"名前":2,"über":3,"dûr":4}"#,
    );
    same_as("{😀: 1}", r#"{"😀":1}"#);
    // the zero width joiner stays allowed
    same_as("{a\u{200d}b: 1}", "{\"a\u{200d}b\":1}");
}

#[test]
fn identifier_followed_by_comment_or_newline() {
    same_as("{a// c\n: 1}", r#"{"a":1}"#);
    same_as("{a\n:\n1}", r#"{"a":1}"#);
    same_as("{a\t: 1}", r#"{"a":1}"#);
}

#[test]
fn long_identifiers_cross_blocks() {
    let key = "k".repeat(150);
    same_as(&format!("{{{key}: 1}}"), &format!(r#"{{"{key}":1}}"#));
}

#[test]
fn repeated_keys_last_wins() {
    same_as(r#"{a: 1, "a": 2}"#, r#"{"a":2}"#);
}

#[test]
fn bad_first_characters() {
    for doc in [
        "{1a: 1}", "{-a: 1}", "{+a: 1}", "{.a: 1}", "{#a: 1}", "{$a: 1}", "{!a: 1}", "{?a: 1}",
        "{&a: 1}", "{|a: 1}", "{<a: 1}", "{>a: 1}", "{~a: 1}", "{%a: 1}", "{^a: 1}", "{`a: 1}",
        "{'a': 1}", "{(a: 1}", "{)a: 1}", "{=a: 1}", "{;a: 1}", "{*a: 1}", "{\\a: 1}",
    ] {
        invalid(doc);
    }
}

#[test]
fn bad_characters_inside() {
    for doc in [
        "{a'b: 1}",
        "{a(b: 1}",
        "{a)b: 1}",
        "{a=b: 1}",
        "{a;b: 1}",
        "{a*b: 1}",
        "{a\\b: 1}",
        "{a`b: 1}",
        "{a\"b\": 1}",
        "{a/b: 1}",
        "{a b: 1}",
        "{a\u{7f}b: 1}",
        "{a\u{1}b: 1}",
    ] {
        invalid(doc);
    }
}

#[test]
fn excluded_non_ascii() {
    for cp in [
        0x80, 0x85, 0x9b, 0x9f, 0xa0, 0x1680, 0x2000, 0x2005, 0x200a, 0x200b, 0x2028, 0x2029,
        0x202f, 0x205f, 0x3000, 0xfeff,
    ] {
        let c = char::from_u32(cp).unwrap();
        invalid(&format!("{{a{c}b: 1}}"));
        invalid(&format!("{{a{c}: 1}}"));
        invalid(&format!("{{{c}a: 1}}"));
    }
}

#[test]
fn neighbors_of_excluded_non_ascii_are_allowed() {
    // U+00A1, U+167F, U+200C (ZWNJ), U+2027, U+202A (bidi), U+205E, U+3001, U+FEFE
    for cp in [0xa1, 0x167f, 0x200c, 0x2027, 0x202a, 0x205e, 0x3001, 0xfefe] {
        let c = char::from_u32(cp).unwrap();
        same_as(&format!("{{a{c}b: 1}}"), &format!(r#"{{"a{c}b":1}}"#));
    }
}

#[test]
fn identifiers_are_keys_only() {
    invalid("[a]");
    invalid("{a: b}");
    invalid("a");
    invalid("{a}");
    invalid("{a 1}");
    invalid("{a: 1 b}");
}
