#!/usr/bin/env python3
"""Nightly benchmark of the FRED parser against the simd-json import.

Measures the upstream import commit and every commit that changed the
parser, in several interleaved rounds (each round runs every commit once,
in random order). Each commit is compared with upstream *within the same
round*, so slow drift of the machine (temperature, boost, background load)
cancels out; the spread across rounds shows the remaining noise.

Results:
- one JSON file per night in $XDG_DATA_HOME/fred-bench/;
- a Markdown report in .r2/reports/ (read with r2 web).

Usage: fred-rs/bench/nightly.py [--rounds N] [--max-load L] [--only-if-new] [REF...]
With --only-if-new, exit at once unless some commit was never measured
(the systemd timer uses it).
REF defaults to every local branch. Stdlib only.

Commits that implement a feature listed in VARIANTS are measured again on
a corpus variant (key `<commit>+<variant>`), still against upstream on the
original corpus.
"""

import argparse
import datetime as dt
import json
import os
import random
import statistics
import subprocess
import sys
import time
from pathlib import Path

UPSTREAM = "59b5d81"  # simd-json 0.19.0 imported unchanged (ADR 0001)
# The crate lived in rust/ before it moved to fred-rs/ (ADR 0012); older
# commits are still measured from there.
DIRS = ["fred-rs", "rust"]
PATHS = [f"{d}/{p}" for d in DIRS for p in ("src", "Cargo.toml", "benches")]
THRESHOLD = 2.0  # max regression on pure JSON, % (ADR 0001)
BENCH = "to_tape"
FUNCTION = "simd_json__to_tape_with_buffers"
# variant -> file whose presence in a commit means it parses that variant.
# The bench reads the corpus from $FRED_BENCH_DATA (default data/).
VARIANTS = {
    "nocommas": "tests/commas.rs",  # ADR 0004, bench/nocommas.py
    "nokeyquotes": "tests/identifiers.rs",  # ADR 0003, bench/nokeyquotes.py
}

ROOT = Path(__file__).resolve().parents[2]
CACHE = Path(os.environ.get("XDG_CACHE_HOME", Path.home() / ".cache")) / "fred-bench"
DATA = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share")) / "fred-bench"


def git(*args):
    return subprocess.run(
        ["git", "-C", str(ROOT), *args], check=True, capture_output=True, text=True
    ).stdout.strip()


def commits_to_measure(refs):
    """Upstream plus every commit after it that touched the parser."""
    upstream = git("rev-parse", UPSTREAM)
    refs = refs or git("for-each-ref", "--format=%(refname:short)", "refs/heads").split()
    found = []
    for line in git("rev-list", "--reverse", *refs, f"^{upstream}", "--", *PATHS).splitlines():
        if line not in found:
            found.append(line)
    return [upstream, *found]


def with_variants(commits):
    """Measurement keys: every commit, plus `<commit>+<variant>` where supported."""
    keys = list(commits)
    for c in commits[1:]:
        for variant, marker in VARIANTS.items():
            ok = any(subprocess.run(["git", "-C", str(ROOT), "cat-file", "-e", f"{c}:{d}/{marker}"],
                                    capture_output=True).returncode == 0 for d in DIRS)
            if ok:
                keys.append(f"{c}+{variant}")
    return keys


def prepare(commit):
    """Check out `commit` in its own worktree and build the bench binary."""
    tree = CACHE / "worktrees" / commit[:12]
    if not tree.exists():
        git("worktree", "add", "--detach", str(tree), commit)
    data = crate(tree) / "data"
    for corpus in (ROOT / "fred-rs" / "data").iterdir():
        link = data / corpus.name
        if link.is_symlink() and not link.exists():
            link.unlink()  # dangling: the corpus moved (rust/ to fred-rs/)
        if not link.exists() and (corpus.suffix == ".json" or corpus.name in VARIANTS):
            link.symlink_to(corpus)
    run_cargo(commit, ["--no-run"])
    return tree


def crate(tree):
    """The crate folder of a checked-out commit."""
    return next(tree / d for d in DIRS if (tree / d).is_dir())


def run_cargo(commit, extra, data="data"):
    tree = CACHE / "worktrees" / commit[:12]
    env = dict(os.environ, RUSTC_WRAPPER="", FRED_BENCH_DATA=data,
               CARGO_TARGET_DIR=str(CACHE / "target" / commit[:12]))
    subprocess.run(
        ["cargo", "bench", "--features", "bench-all", "--bench", BENCH, *extra],
        cwd=crate(tree), env=env, check=True,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )


def wait_for_idle(max_load):
    while os.getloadavg()[0] > max_load:
        print(f"load {os.getloadavg()[0]:.2f} > {max_load}, waiting", flush=True)
        time.sleep(60)


def measure(key, label):
    """Run the bench once; return {file: mean ns per iteration}."""
    commit, _, variant = key.partition("+")
    if variant:
        label = f"{label}-{variant}"
    run_cargo(commit, ["--", "--save-baseline", label, "--noplot"],
              data=f"data/{variant}" if variant else "data")
    out = CACHE / "target" / commit[:12] / "criterion"
    means = {}
    for est in out.glob(f"*/{FUNCTION}/{label}/estimates.json"):
        group = est.parents[2].name
        means[group] = json.loads(est.read_text())["mean"]["point_estimate"]
    return means


def subject(key):
    commit, _, variant = key.partition("+")
    s = git("log", "-1", "--format=%h %s", commit)
    return f"{s} [corpus: {variant}]" if variant else s


def report(night, results, commits, rounds):
    upstream = commits[0]
    files = sorted(results[upstream][0])
    lines = [
        "---",
        f"title: Nightly benchmark {night}",
        "---",
        "",
        f"# Nightly benchmark {night}",
        "",
        f"`{BENCH}` throughput change against upstream (`{UPSTREAM}`), paired",
        f"per round, median of {rounds} rounds, [min, max] in brackets.",
        f"Limit: -{THRESHOLD}% on any file (ADR 0001).",
        "",
    ]
    for commit in commits[1:]:
        lines += [f"## {subject(commit)}", "", "| file | change | rounds | |", "|---|---|---|---|"]
        for f in files:
            # throughput ratio = upstream time / commit time
            changes = [
                (results[upstream][r][f] / results[commit][r][f] - 1) * 100
                for r in range(rounds)
            ]
            med = statistics.median(changes)
            ok = "ok" if med >= -THRESHOLD else "REGRESSION"
            lines.append(
                f"| {f} | {med:+.2f}% | [{min(changes):+.2f}, {max(changes):+.2f}] | {ok} |"
            )
        lines.append("")
    # Noise floor: the same upstream binary across rounds.
    lines += ["## Noise (upstream across rounds)", "", "| file | spread |", "|---|---|"]
    for f in files:
        times = [results[upstream][r][f] for r in range(rounds)]
        spread = (max(times) / min(times) - 1) * 100
        lines.append(f"| {f} | {spread:.2f}% |")
    path = ROOT / ".r2" / "reports" / f"bench-{night}.md"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n")
    return path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("refs", nargs="*")
    ap.add_argument("--rounds", type=int, default=5)
    ap.add_argument("--max-load", type=float, default=0.5)
    ap.add_argument("--only-if-new", action="store_true")
    args = ap.parse_args()

    # start time, not just the date: several runs a day must not overwrite
    # each other's report and results
    night = dt.datetime.now().strftime("%Y-%m-%d-%H%M")
    commits = commits_to_measure(args.refs)
    measured_file = DATA / "measured.txt"
    measured = set(measured_file.read_text().split()) if measured_file.exists() else set()
    if args.only_if_new and set(commits[1:]) <= measured:
        print("no new commits to measure")
        return
    print(f"{len(commits)} commits, {args.rounds} rounds", flush=True)
    for script in ("nocommas.py", "nokeyquotes.py"):
        subprocess.run([sys.executable, str(Path(__file__).with_name(script))], check=True)
    for c in commits:
        prepare(c)

    commits = with_variants(commits)
    results = {c: [] for c in commits}
    for r in range(args.rounds):
        order = commits[:]
        random.shuffle(order)
        for c in order:
            wait_for_idle(args.max_load)
            print(f"round {r + 1}: {subject(c)}", flush=True)
            results[c].append(measure(c, f"{night}-r{r}"))

    DATA.mkdir(parents=True, exist_ok=True)
    (DATA / f"{night}.json").write_text(json.dumps(
        {"night": night, "bench": BENCH, "rounds": args.rounds,
         "results": {c: results[c] for c in commits}}, indent=1))
    plain = {c for c in commits if "+" not in c}
    measured_file.write_text("\n".join(sorted(measured | plain)) + "\n")
    print(report(night, results, commits, args.rounds))


if __name__ == "__main__":
    sys.exit(main())
