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

use simd_json::OwnedValue;

/// FRED features (ADRs in `dev/adr/`) implemented by this parser.
const FEATURES: &[&str] = &["comments", "commas", "identifiers"];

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

fn parse(path: &Path) -> Result<OwnedValue, simd_json::Error> {
    let mut bytes = fs::read(path).unwrap();
    simd_json::to_owned_value(&mut bytes)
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
            match (kind, parse(&path)) {
                ("valid", Ok(got)) => {
                    let mut want = fs::read(path.with_extension("json")).unwrap();
                    let want = simd_json::to_owned_value(&mut want).unwrap();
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
