//! FRED line comments: `//` up to the end of the line, wherever whitespace
//! is allowed. Stage 1 works on 64-byte blocks, so most cases are checked at
//! every offset to cross block boundaries.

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
fn comment_before_and_after_value() {
    same_as("// head\n[1, 2]\n// tail\n", "[1,2]");
    same_as("[1, 2] // tail without newline", "[1,2]");
    same_as("[1, 2]//", "[1,2]");
}

#[test]
fn comment_between_items() {
    same_as("[1, // one\n 2 // two\n]", "[1,2]");
    same_as("{\"a\": // key a\n 1}", "{\"a\":1}");
    same_as("{\"a\" // before colon\n : 1}", "{\"a\":1}");
}

#[test]
fn comment_right_after_atoms() {
    same_as("[1// c\n]", "[1]");
    same_as("[1.5e3// c\n]", "[1.5e3]");
    same_as("[true// c\n, false// c\n, null// c\n]", "[true,false,null]");
    same_as("\"s\"// c", "\"s\"");
    same_as("12// c", "12");
}

#[test]
fn structurals_and_quotes_inside_comments_are_ignored() {
    same_as("[1 // \" { [ ] } : , \n]", "[1]");
    same_as("[1 // \"unclosed\n, \"x\"]", "[1,\"x\"]");
    same_as("[1 // \\\" escaped quote\n]", "[1]");
    same_as("[1 // ends with backslash \\\n, 2]", "[1,2]");
    same_as("[1 // a\tb \"c\td\"\n]", "[1]");
    same_as("[1 // // nested slashes ///\n]", "[1]");
}

#[test]
fn slashes_inside_strings_are_not_comments() {
    same_as("[\"http://x/y\", \"//\"]", "[\"http://x/y\",\"//\"]");
    same_as("[\"a\\\"//b\"]", "[\"a\\\"//b\"]");
}

#[test]
fn many_comments_in_one_block() {
    same_as("[1//a\n,2//b\n,3//c\n,4//d\n,5//e\n]", "[1,2,3,4,5]");
}

#[test]
fn long_comment_spanning_blocks() {
    let long = "x\"{".repeat(100);
    same_as(&format!("[1, // {long}\n 2]"), "[1,2]");
    same_as(&format!("[1] // {long}"), "[1]");
}

#[test]
fn lone_slash_is_an_error() {
    invalid("[1 / 2]");
    invalid("[1] /");
    invalid("[1, /x\n 2]");
    invalid("/");
}

#[test]
fn block_comments_are_not_supported() {
    invalid("[1 /* c */]");
}

#[test]
fn comment_alone_is_not_a_document() {
    invalid("// nothing");
}
