# fred

FRED (Flexible REpresentation of Data) is a data-interchange format meant to be
easy for humans to read and write and easy to parse, with more types than
JSON, tags and metadata. This monorepo holds the language definition, its
implementations and the shared test suite.

## Language

Everything in English: code, comments, docs, commit messages and the
documents in `dev/` (issues, ADRs, RFCs, notes) and `GLOSSARY.md`.

## Commands

Each implementation is its own project; run its commands from its folder.

- `python/`: `PYTHONPATH=. uv run --no-project --python 3.11 --with pytest --with "lark-parser<0.13" --with hypothesis python -m pytest`.
  The code needs lark before 1.0 (`InlineTransformer`); there is no
  dependency list in `pyproject.toml` yet. 8 of 56 tests fail as of the
  monorepo import.
- `javascript/`: `npm install && npm test` (jest).
- `haskell/`: `stack test` (resolver lts-13.14).
- `glue/`: `pytest` (reads `pytest.ini`, sources in `src/`).
- `forms/`: `pytest`.

## Map

- `spec/`: the language definition: `README.md` (the format by example) and
  `grammar.lark`.
- `python/`: the reference implementation: parser, decoder, encoder, types
  and a schema module.
- `haskell/`, `javascript/`: ports of the parser.
- `rust/`: an early parser prototype, a single `fred.rs`.
- `test-suite/`: valid and invalid FRED documents, with the expected JSON
  output, shared by every implementation.
- `forms/`: Reform, FRED descriptions of HTML forms for Django and WTForms.
- `glue/`: Glue, a related markup language, a type-safe JSON alternative.

## Rules

Conventions no linter or test checks.

## Standing orders

Maintenance an agent may do without an approved issue, such as updating
dependencies or fixing lint warnings.
