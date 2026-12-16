//! Integers beyond 64 bits (ADR 0014): the literal as written, in the tape
//! and in the values.
#![cfg(not(any(feature = "128bit", feature = "big-int-as-float")))]
#![allow(clippy::redundant_closure)]

use fred_format::fred::BigInt;
use fred_format::prelude::*;
use fred_format::{BorrowedValue, Buffers, Node, OwnedValue, Tape, ValueType};

const BIG: [&str; 12] = [
    "18446744073709551616",
    "-9223372036854775809",
    "-18446744073709551616",
    "1000000000000000000000000000000",
    "340282366920938463463374607431768211456",
    "18_446_744_073_709_551_616",
    "-9_223372036854775809",
    "0x1_0000_0000_0000_0000",
    "0xFFffFFffFFffFFffF",
    "0x0001_0000_0000_0000_0000",
    "0o2000000000000000000000",
    "0b1_00000000_00000000_00000000_00000000_00000000_00000000_00000000_00000000",
];

fn parse(doc: &str) -> Result<OwnedValue, fred_format::Error> {
    fred_format::to_owned_value(&mut doc.as_bytes().to_vec())
}

fn big(literal: &str) -> OwnedValue {
    OwnedValue::BigInt(BigInt::new(literal.into()).expect("an integer"))
}

/// The document of a value, where `N` stands for the integer, and the path
/// to it.
fn check(doc: &str, get: impl Fn(&OwnedValue) -> Option<&OwnedValue>) {
    for literal in BIG {
        for pad in 0..=70 {
            let doc = format!("{}{}", " ".repeat(pad), doc.replace('N', literal));
            let value = parse(&doc).unwrap_or_else(|e| panic!("{doc:?}: {e}"));
            let Some(OwnedValue::BigInt(n)) = get(&value) else {
                panic!("{doc:?} gave {value:?}");
            };
            assert_eq!(n.as_str(), literal, "{doc:?}");
        }
    }
}

#[test]
fn places() {
    check("N", |v| Some(v));
    check("N // comment", |v| Some(v));
    check("N\n", |v| Some(v));
    check("[N]", |v| v.get_idx(0));
    check("[1, N, 2]", |v| v.get_idx(1));
    check("[1 N 2]", |v| v.get_idx(1));
    check(r#"{"a":N}"#, |v| v.get("a"));
    check(r#"{"a":N,"b":1}"#, |v| v.get("a"));
    check("{a: N b: [N]}", |v| v.get("b")?.get_idx(0));
    check("{a: 1} * b: N * c: 2", |v| v.get("b"));
    check("x N", |v| match v {
        OwnedValue::Tagged(t) => Some(&t.value),
        _ => None,
    });
}

#[test]
fn limits_stay_static() {
    for (doc, want) in [
        ("18446744073709551615", OwnedValue::from(u64::MAX)),
        ("-9223372036854775808", OwnedValue::from(i64::MIN)),
        ("0xFFFF_FFFF_FFFF_FFFF", OwnedValue::from(u64::MAX)),
        ("0x0000_FFFF_FFFF_FFFF_FFFF", OwnedValue::from(u64::MAX)),
    ] {
        assert_eq!(parse(doc).expect(doc), want);
    }
}

#[test]
fn invalid() {
    for doc in [
        "018446744073709551616",
        "-018446744073709551616",
        "+18446744073709551616",
        "18446744073709551616_",
        "18446744073709551616__0",
        "18446744073709551616a",
        "-18446744073709551616a",
        "18446744073709551616.",
        "-0x10000000000000000",
        "0x_10000000000000000",
        "0x1000000000000000g",
        "0o2000000000000000000008",
        "[18446744073709551616:5]",
        "[18446744073709551616 :5]",
        "[18446744073709551616:00]",
        "{a: 18446744073709551616:5}",
        "{a: 18446744073709551616 :5}",
        "{a: -18446744073709551616:5}",
        "{18446744073709551616: 1}",
        "18446744073709551616:5",
        "18446744073709551616 1",
        "{a: 1} * a: 18446744073709551616:5",
        "-18446744073709551616 -1",
        "1e400",
    ] {
        for pad in 0..=70 {
            let doc = format!("{}{doc}", " ".repeat(pad));
            assert!(parse(&doc).is_err(), "{doc:?} parsed");
        }
    }
}

#[test]
fn tape_borrows_the_input() {
    let mut doc = b"[1 -18446744073709551616]".to_vec();
    let range = doc.as_ptr_range();
    let tape = fred_format::to_tape(&mut doc).expect("valid");
    let Node::BigInt(n) = tape.0[2] else {
        panic!("{:?}", tape.0[2]);
    };
    assert_eq!(n.as_str(), "-18446744073709551616");
    assert!(range.contains(&n.as_str().as_ptr()));
    assert_eq!(tape.0[2].value_type(), ValueType::Custom("bigint"));
    assert_eq!(tape.as_value().encode(), "[1,-18446744073709551616]");
}

#[test]
fn reused_buffers() {
    let mut buffers = Buffers::default();
    let mut doc = b"[18446744073709551616]".to_vec();
    let mut tape = Tape::null();
    fred_format::fill_tape(&mut doc, &mut buffers, &mut tape).expect("valid");
    let mut other = b"[99999999999999999999]".to_vec();
    fred_format::to_borrowed_value_with_buffers(&mut other, &mut buffers).expect("valid");
    assert_eq!(tape.as_value().encode(), "[18446744073709551616]");
}

#[test]
fn values() {
    let doc = "{a: [18446744073709551616 0x1_0000_0000_0000_0000]}";
    let text = r#"{"a":[18446744073709551616,0x1_0000_0000_0000_0000]}"#;
    let mut bytes = doc.as_bytes().to_vec();
    let borrowed: BorrowedValue = fred_format::to_borrowed_value(&mut bytes).expect("valid");
    let owned = parse(doc).expect("valid");
    assert_eq!(borrowed.encode(), text);
    assert_eq!(owned.encode(), text);
    assert_eq!(owned, borrowed);
    assert_eq!(owned, OwnedValue::from(borrowed.clone_static()));
    assert_eq!(borrowed, BorrowedValue::from(owned.clone()));
    assert_eq!(owned["a"][0].value_type(), ValueType::Custom("bigint"));
    assert_eq!(owned["a"][0], owned["a"][1]);
    assert_eq!(owned["a"][0].to_string(), "18446744073709551616");
    assert!(owned["a"][0].as_u64().is_none());
}

#[test]
fn equality() {
    // Every integer of a group is the same number.
    let groups = [
        &["0", "-0", "0x00"][..],
        &["1", "0b1"],
        &["-1"],
        &["4294967296", "0x1_0000_0000", "4_294_967_296"],
        &[
            "18446744073709551616",
            "0x10000000000000000",
            BIG[5],
            BIG[10],
            BIG[11],
        ],
        &["-18446744073709551616"],
        &["18446744073709551617", "0x1_0000_0000_0000_0001"],
    ];
    for (i, a) in groups.iter().enumerate() {
        for (j, b) in groups.iter().enumerate() {
            for (x, y) in a.iter().flat_map(|x| b.iter().map(move |y| (x, y))) {
                assert_eq!(big(x) == big(y), i == j, "{x} {y}");
            }
        }
    }
}

#[test]
fn not_integers() {
    for text in [
        "", "-", "1.0", "1e5", "01", "_1", "1_", "0x", "-0x1", "0X1", "+1", " 1", "é",
    ] {
        assert!(BigInt::new(text).is_none(), "{text:?}");
    }
}

#[cfg(feature = "serde_impl")]
#[test]
fn serde_has_no_big_integer() {
    use fred_format::serde::{from_slice, to_string};
    let value = parse("[18446744073709551616]").expect("valid");
    assert!(to_string(&value).is_err());
    assert!(from_slice::<Vec<u64>>(&mut b"[18446744073709551616]".to_vec()).is_err());
    assert!(from_slice::<OwnedValue>(&mut b"[18446744073709551616]".to_vec()).is_err());
    assert!(TryInto::<serde_json::Value>::try_into(value).is_err());
}

#[cfg(feature = "num-bigint")]
#[test]
fn num_bigint() {
    use std::str::FromStr;
    let two_64 = num_bigint::BigInt::from(u64::MAX) + 1;
    for literal in [BIG[0], BIG[5], BIG[7], BIG[9], BIG[10], BIG[11]] {
        assert_eq!(BigInt::new(literal).expect(literal).to_num(), two_64);
    }
    let literal = "-1000000000000000000000000000000";
    let n = num_bigint::BigInt::from_str(literal).expect(literal);
    assert_eq!(BigInt::new(literal).expect(literal).to_num(), n);
    assert_eq!(BigInt::from(&n).as_str(), literal);
}
