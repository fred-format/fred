"""Command line: `python -m fred_ref lint FILE...` (or `fred-ref lint FILE...`).

Prints `path:line:column: code: message` for each diagnostic. Exit status:
0 when there is none, 1 when there are diagnostics, 2 when a file cannot
be read.
"""

import argparse
import sys

from .lint import lint


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="fred-ref", description="FRED reference tools")
    commands = parser.add_subparsers(dest="command", required=True)
    lint_cmd = commands.add_parser("lint", help="report risky or non-portable FRED")
    lint_cmd.add_argument("files", nargs="+", help="FRED files ('-' reads standard input)")
    args = parser.parse_args(argv)

    status = 0
    for path in args.files:
        try:
            data = sys.stdin.buffer.read() if path == "-" else open(path, "rb").read()
        except OSError as e:
            print(f"{path}: {e.strerror}", file=sys.stderr)
            status = 2
            continue
        for diagnostic in lint(data):
            print(f"{path}:{diagnostic}")
            status = max(status, 1)
    return status


if __name__ == "__main__":
    sys.exit(main())
