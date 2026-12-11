//! Runs JSONTestSuite (test-suite/json/jsontestsuite) against the parser.
//! `y_` cases must parse, `n_` cases must fail; `i_` cases are only reported.

use std::{fs, path::Path};

fn parses(path: &Path) -> bool {
    let mut bytes = fs::read(path).unwrap();
    simd_json::to_owned_value(&mut bytes).is_ok()
}

#[test]
fn jsontestsuite() {
    let dir = Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../test-suite/json/jsontestsuite/test_parsing");
    let mut entries: Vec<_> = fs::read_dir(&dir)
        .unwrap()
        .map(|e| e.unwrap().path())
        .collect();
    entries.sort();

    let mut failures = Vec::new();
    for path in &entries {
        let name = path.file_name().unwrap().to_string_lossy().into_owned();
        let ok = parses(path);
        match &name[..2] {
            "y_" if !ok => failures.push(format!("rejected valid: {name}")),
            "n_" if ok => failures.push(format!("accepted invalid: {name}")),
            "i_" => println!("{} {name}", if ok { "accept" } else { "reject" }),
            _ => {}
        }
    }
    assert!(failures.is_empty(), "{}", failures.join("\n"));
}
