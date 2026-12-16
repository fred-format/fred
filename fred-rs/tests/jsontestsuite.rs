//! Runs the shared test suites against the parser:
//!
//! - JSONTestSuite (`test-suite/json/jsontestsuite`): `y_` cases must parse;
//!   `n_` cases must fail unless `test-suite/json/valid-fred.txt` lists them
//!   under a feature this parser implements; `i_` cases are only reported.
//! - The FRED suite (`test-suite/fred`), for the implemented features. A
//!   case belongs to the feature its file name starts with.

use std::{
    fs,
    path::{Path, PathBuf},
};

use fred_format::{OwnedValue, StaticNode, prelude::ValueAsScalar};

/// FRED features (ADRs in `dev/adr/`) implemented by this parser.
const FEATURES: &[&str] = &[
    "comments",
    "commas",
    "identifiers",
    "floats",
    "numbers",
    "dates",
    "bytes",
    "raw",
    "tags",
    "append",
];

fn suite(rel: &str) -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../test-suite")
        .join(rel)
}

fn files(dir: &Path, ext: &str) -> Vec<PathBuf> {
    let mut entries: Vec<_> = fs::read_dir(dir)
        .unwrap()
        .map(|e| e.unwrap().path())
        .filter(|p| p.extension().is_some_and(|x| x == ext))
        .collect();
    entries.sort();
    entries
}

fn name(path: &Path) -> String {
    path.file_name().unwrap().to_string_lossy().into_owned()
}

fn parse(path: &Path) -> Result<OwnedValue, fred_format::Error> {
    let mut bytes = fs::read(path).unwrap();
    fred_format::to_owned_value(&mut bytes)
}

/// Turns the date and bytes envelopes of an expected JSON (`{"$date": "..."}`) into
/// values, parsing the text with the parser under test. The text keeps the
/// form it was written in (`14:35:54.830`), so comparing values, not text,
/// ignores the spelling.
fn from_expected_json(v: OwnedValue) -> OwnedValue {
    match v {
        OwnedValue::Object(o) if o.len() == 1 => {
            let (key, value) = o.iter().next().unwrap();
            if let ("$date" | "$time" | "$datetime", Some(text)) = (key.as_str(), value.as_str()) {
                let mut bytes: Vec<u8> = text.as_bytes().to_vec();
                return fred_format::to_owned_value(&mut bytes).unwrap();
            }
            if let ("$bytes", Some(text)) = (key.as_str(), value.as_str()) {
                let mut bytes: Vec<u8> = format!("#\"{text}\"").into_bytes();
                return fred_format::to_owned_value(&mut bytes).unwrap();
            }
            OwnedValue::Object(Box::new(
                o.into_iter()
                    .map(|(k, v)| (k, from_expected_json(v)))
                    .collect(),
            ))
        }
        OwnedValue::Array(a) => {
            OwnedValue::Array(Box::new(a.into_iter().map(from_expected_json).collect()))
        }
        OwnedValue::Object(o) => OwnedValue::Object(Box::new(
            o.into_iter()
                .map(|(k, v)| (k, from_expected_json(v)))
                .collect(),
        )),
        v => v,
    }
}

/// Writes the non-finite floats and the tags the way the expected JSON of
/// the FRED suite does (`{"$float": "nan"}`, `{"$tag": ..., "$value": ...}`),
/// so NaN compares equal.
fn as_expected_json(v: OwnedValue) -> OwnedValue {
    match v {
        OwnedValue::Tagged(t) => {
            let mut obj = fred_format::owned::Object::new();
            obj.insert("$tag".into(), OwnedValue::from(t.name.as_str()));
            if let Some(meta) = t.meta.as_object() {
                obj.insert(
                    "$meta".into(),
                    as_expected_json(OwnedValue::from(meta.clone())),
                );
            }
            obj.insert("$value".into(), as_expected_json(t.value));
            OwnedValue::from(obj)
        }
        OwnedValue::Static(StaticNode::F64(f)) if !f.is_finite() => {
            let text = if f.is_nan() {
                "nan"
            } else if f > 0.0 {
                "inf"
            } else {
                "-inf"
            };
            let mut obj = fred_format::owned::Object::new();
            obj.insert("$float".into(), OwnedValue::from(text));
            OwnedValue::from(obj)
        }
        OwnedValue::Array(a) => {
            OwnedValue::Array(Box::new(a.into_iter().map(as_expected_json).collect()))
        }
        OwnedValue::Object(o) => OwnedValue::from(
            o.into_iter()
                .map(|(k, v)| (k, as_expected_json(v)))
                .collect::<fred_format::owned::Object>(),
        ),
        v => v,
    }
}

/// `n_` files that are valid FRED, with the feature that makes them valid.
fn valid_fred() -> Vec<(String, String)> {
    fs::read_to_string(suite("json/valid-fred.txt"))
        .unwrap()
        .lines()
        .map(|l| l.split('#').next().unwrap().trim())
        .filter(|l| !l.is_empty())
        .map(|l| {
            let mut parts = l.split_whitespace();
            let file = parts.next().unwrap().to_string();
            let feature = parts.next().unwrap().to_string();
            (file, feature)
        })
        .collect()
}

fn implemented(feature: &str) -> bool {
    FEATURES.contains(&feature)
}

#[test]
fn jsontestsuite() {
    let valid_fred = valid_fred();
    let mut failures = Vec::new();
    for path in files(&suite("json/jsontestsuite/test_parsing"), "json") {
        let name = name(&path);
        let ok = parse(&path).is_ok();
        let fred_feature = valid_fred.iter().find(|(f, _)| *f == name).map(|(_, x)| x);
        match &name[..2] {
            "y_" if !ok => failures.push(format!("rejected valid: {name}")),
            "n_" => {
                let should_parse = fred_feature.is_some_and(|f| implemented(f));
                if ok != should_parse {
                    failures.push(format!("{name}: parsed={ok}, expected {should_parse}"));
                }
            }
            "i_" => println!("{} {name}", if ok { "accept" } else { "reject" }),
            _ => {}
        }
    }
    assert!(failures.is_empty(), "{}", failures.join("\n"));
}

#[test]
fn fred_suite() {
    let mut failures = Vec::new();
    for kind in ["valid", "invalid"] {
        for path in files(&suite("fred").join(kind), "fred") {
            let name = name(&path);
            let feature = name.split('-').next().unwrap();
            if !implemented(feature) {
                continue;
            }
            // With this feature, big integers are only read in decimal.
            if cfg!(feature = "big-int-as-float") && name == "numbers-big.fred" {
                continue;
            }
            match (kind, parse(&path)) {
                ("valid", Ok(got)) => {
                    let got = as_expected_json(got);
                    let mut want = fs::read(path.with_extension("json")).unwrap();
                    let want = from_expected_json(fred_format::to_owned_value(&mut want).unwrap());
                    if got != want {
                        failures.push(format!("{name}: got {got}, want {want}"));
                    }
                }
                ("valid", Err(e)) => failures.push(format!("{name}: {e}")),
                ("invalid", Ok(got)) => failures.push(format!("{name}: parsed as {got}")),
                _ => {}
            }
        }
    }
    assert!(failures.is_empty(), "{}", failures.join("\n"));
}
