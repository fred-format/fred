# FRED

FRED (Flexible REpresentation of Data) is a data-interchange format, created to be easy for humans to read and write but also easy to create parsers.

- `spec/`: the language definition (grammar and description).
- `python/`: the reference implementation in Python.
- `haskell/`: the Haskell implementation.
- `javascript/`: the JavaScript implementation.
- `rust/`: an early Rust parser prototype.
- `test-suite/`: a language-agnostic test suite of valid and invalid FRED documents shared by the implementations.
- `forms/`: Reform, a FRED representation of HTML forms for Django and WTForms.
- `glue/`: Glue, a related markup language designed as a type-safe JSON alternative.
