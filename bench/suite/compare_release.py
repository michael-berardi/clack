#!/usr/bin/env python3
"""No release is slower than the one before it.

  compare_release.py --old <clack of the last release> [--new build/clack] [--reps 9] [--only a,b]

Builds every program of this folder with both compilers and runs them in turns. Judged by cycles, which other work on the
machine moves little (by CPU time where the system does not count them). A program that takes over 4% more, in the median and at best,
is measured again with three times the runs; if it still does, it is named and the exit code is 1. The time to compile them all counts, too, with 15%.
"""
import argparse, os, shutil, statistics, subprocess, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_suite import HERE, run_once, same_file

SLOWER, SLOWER_BUILD = 1.04, 1.15


def build(clack, source, out, cache):
    """CPU seconds of one build with nothing kept from before."""
    before = os.times()
    p = subprocess.run([clack, "build", "--release", "--no-cache", "-o", out, source], capture_output=True, text=True,
                       env=dict(os.environ, CLACK_CACHE_DIR=cache))
    if p.returncode:
        sys.exit(f"{clack} does not build {source}\n{p.stdout}{p.stderr}")
    after = os.times()
    return after.children_user + after.children_system - before.children_user - before.children_system


def ratio(programs, reps, scratch, name):
    cost = {"old": [], "new": []}
    for rep in range(reps):
        said = set()
        for which in (("old", "new") if rep % 2 else ("new", "old")):
            r = run_once(programs[which], scratch)
            if r["code"]:
                sys.exit(f"{name}: the program of the {which} compiler ended with {r['code']}\n{r['err'][-1000:]}")
            said.add(r["out"])
            cost[which].append(r["cycles"] or r["cpu_ms"])
        if len(said) > 1:
            sys.exit(f"{name}: the two programs print different things\n" + "\n---\n".join(said))
    median = {k: statistics.median(v) for k, v in cost.items()}
    return median["new"] / median["old"], min(cost["new"]) / min(cost["old"])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--old", required=True)
    ap.add_argument("--new", default=os.path.join(HERE, "..", "..", "build", "clack"))
    ap.add_argument("--reps", type=int, default=9)
    ap.add_argument("--only")
    a = ap.parse_args()
    old, new = (os.path.abspath(shutil.which(x) or x) for x in (a.old, a.new))
    names = a.only.split(",") if a.only else sorted(d for d in os.listdir(HERE) if os.path.exists(os.path.join(HERE, d, "main.clack")))
    says = [subprocess.run([x, "--version"], capture_output=True, text=True, check=True).stdout.strip() for x in (old, new)]
    if same_file(old, new):
        sys.exit("both are the same compiler: --old is that of the last release")
    print(f"{says[0]} -> {says[1]}, cycles, median (best)")
    slower, compile_time = [], {"old": 0.0, "new": 0.0}
    with tempfile.TemporaryDirectory(prefix="clack-compare-") as work:
        for name in names:
            source = os.path.join(HERE, name, "main.clack")
            programs = {k: os.path.join(work, f"{name}.{k}") for k in ("old", "new")}
            for k, clack in (("old", old), ("new", new)):
                compile_time[k] += min(build(clack, source, programs[k], os.path.join(work, "cache." + k)) for _ in range(2))
            if same_file(programs["old"], programs["new"]):
                print(f"  {name:15} the same program")
                continue
            median, best = ratio(programs, a.reps, work, name)
            if min(median, best) > SLOWER:
                median, best = ratio(programs, a.reps * 3, work, name)
            bad = min(median, best) > SLOWER
            if bad:
                slower.append(name)
            print(f"  {name:15} {median:.3f} ({best:.3f}){'  SLOWER' if bad else ''}", flush=True)
    built = compile_time["new"] / compile_time["old"]
    print(f"  compiling them  {built:.3f}")
    if built > SLOWER_BUILD:
        slower.append("compiling")
    print("SLOWER: " + ", ".join(slower) if slower else "OK")
    return 1 if slower else 0


if __name__ == "__main__":
    sys.exit(main())
