#!/usr/bin/env python3
"""Cross-language run-time benchmark harness (standard library only).

  run_suite.py [--clack PATH] [--blood PATH] [--only a,b] [--reps N] [--build-reps N]
               [--langs c,rust,go,swift,clack,blood,blood-o3] [--out FILE]

Builds every workload folder (main.c, main.rs, main.go, main.swift, main.clack, main.blood)
in release mode, checks that all print the same, then times the programs with the languages
interleaved inside every repetition.

Recorded for every language: wall time (parent clock around start and exit), CPU time (user +
system, from wait4), on macOS also instructions and cycles, peak memory, size of the program,
and with --build-reps the time to build it with an empty cache and after a one-line change.
Judge by CPU time: other work on the machine moves wall time a lot, CPU time little.

Every language is used as it comes, in its own release mode. `blood` is `blood build`; `blood-o3`
is `blood build --opt 3 --lto thin` and is left out where it gives the same program. Blood gets a
HOME and stores of its own below the build folder and Clack a cache of its own, so nothing built
before is reused and nothing is left behind elsewhere.
"""
import argparse, ctypes, json, os, platform, re, selectors, shutil, statistics, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
ALL_LANGS = ["c", "rust", "go", "swift", "clack", "blood", "blood-o3"]
EXT = {"c": "c", "rust": "rs", "go": "go", "swift": "swift", "clack": "clack", "blood": "blood", "blood-o3": "blood"}
CHECKS = {
    "c": "no overflow or bounds checks",
    "rust": "bounds checks on, integer overflow wraps (default of -O)",
    "go": "bounds checks on, integer overflow wraps (the language says so)",
    "swift": "overflow and bounds checks on",
    "clack": "overflow and bounds checks on, left out only where proved impossible",
    "blood": "overflow and bounds checks on, left out only where proved impossible",
    "blood-o3": "overflow and bounds checks on, left out only where proved impossible",
}
TIMEOUT = 120
TIE = 1.03  # closer than this is not called a win for either


def blood_package(folder):
    with open(os.path.join(folder, "package.blood"), "w") as f:
        f.write('Package {\n    name: "bench"\n    version: "0.1.0"\n    entry: "bench.main"\n}\n')


def build_cmd(lang, src, out, a):
    if lang == "c":
        return ["clang", "-O3", "-o", out, src, "-lm"]
    if lang == "rust":
        return ["rustc", "-O", "-o", out, src]
    if lang == "go":
        return ["go", "build", "-o", out, src]
    if lang == "swift":
        return ["swiftc", "-O", "-module-cache-path", os.path.join(a.cache, "swift"), "-o", out, src]
    if lang == "clack":
        return [a.clack, "build", "--release", "-o", out, src]
    if lang == "blood":
        return [a.blood, "build", "-o", out]
    if lang == "blood-o3":
        return [a.blood, "build", "--opt", "3", "--lto", "thin", "-o", out]
    raise ValueError(lang)


def build_env(lang, a):
    env = dict(os.environ)
    if lang == "go":
        env.setdefault("GOFLAGS", "-mod=mod")
        env["GOCACHE"] = os.path.join(a.cache, "go")
    elif lang == "clack":
        env["CLACK_CACHE_DIR"] = os.path.join(a.cache, "clack")
    elif lang.startswith("blood"):
        env["HOME"] = os.path.join(a.cache, lang)
        for k in [k for k in env if k.startswith("BLOOD_")]:
            del env[k]
        os.makedirs(env["HOME"], exist_ok=True)
    return env


def tool(lang, a):
    ask = {"c": ["clang", "--version"], "rust": ["rustc", "--version"], "go": ["go", "version"],
           "swift": ["swiftc", "--version"], "clack": [a.clack, "--version"]}.get(lang, [a.blood, "--version"])
    p = subprocess.run(ask, capture_output=True, text=True, env=build_env(lang, a))
    return ((p.stdout or p.stderr).splitlines() or ["?"])[0]


def source_dir(name, lang, a):
    """A copy of the source for this language: a build may change it and leave stores beside it."""
    d = os.path.join(a.build, "src", name, lang)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    shutil.copy(os.path.join(HERE, name, "main." + EXT[lang]), d)
    if lang.startswith("blood"):
        blood_package(d)
    return d


def timed_build(lang, src, out, a):
    cmd = build_cmd(lang, src, out, a)
    log = os.path.join(a.build, "build.log")
    with open(log, "wb") as f:
        t0 = time.perf_counter()
        p = subprocess.Popen(cmd, cwd=os.path.dirname(src), stdout=f, stderr=f, stdin=subprocess.DEVNULL, env=build_env(lang, a))
        _, status, ru = os.wait4(p.pid, 0)
        wall = time.perf_counter() - t0
    p.returncode = os.waitstatus_to_exitcode(status)
    if p.returncode != 0 or not os.path.exists(out):
        with open(log, errors="replace") as f:
            return None, f"BUILD FAILED {src}: {' '.join(cmd)}\n{f.read()[-4000:]}"
    return {"wall_s": wall, "cpu_s": ru.ru_utime + ru.ru_stime}, None


def edit(src, n):
    """The one-line change: `n` more dots at the start of the last text the program prints."""
    with open(src) as f:
        s = f.read()
    literals = list(re.finditer(r'"(?:[^"\\\n]|\\.)*"', s))
    at = literals[-1].start() + 1
    with open(src, "w") as f:
        f.write(s[:at] + "." * n + s[at:])


def build(name, lang, a):
    d = source_dir(name, lang, a)
    src = os.path.join(d, "main." + EXT[lang])
    out = os.path.join(a.build, f"{name}.{lang}")
    if os.path.exists(out):
        os.unlink(out)
    _, err = timed_build(lang, src, out, a)
    return (None if err else out), src, err


def measure_builds(name, have, a):
    """Build times, the languages in turns: with an empty cache, then after a one-line change."""
    got = {l: {"empty_cache": [], "after_edit": []} for l in have}
    for rep in range(a.build_reps):
        for lang in (have if rep % 2 == 0 else have[::-1]):
            for kind in ("empty_cache", "after_edit"):
                if kind == "empty_cache":
                    src = os.path.join(source_dir(name, lang, a), "main." + EXT[lang])
                    shutil.rmtree(os.path.join(a.cache, lang), ignore_errors=True)
                else:
                    edit(src, 1)
                t, err = timed_build(lang, src, os.path.join(a.build, "timed." + lang), a)
                if err:
                    return None, err
                got[lang][kind].append(t)
    return {l: {k: {m: round(statistics.median(x[m] for x in v), 4) for m in ("wall_s", "cpu_s")}
                for k, v in kinds.items()} for l, kinds in got.items()}, None


def maxrss_bytes(ru):
    # ru_maxrss: bytes on macOS, KiB on Linux
    return ru.ru_maxrss if sys.platform == "darwin" else ru.ru_maxrss * 1024


class RusageV4(ctypes.Structure):  # macOS struct rusage_info_v4; 29 and 30 are instructions and cycles
    _fields_ = [("uuid", ctypes.c_uint8 * 16), ("v", ctypes.c_uint64 * 60)]


def counters(pid):
    """Instructions and cycles of a program that has ended and has not been waited for (macOS)."""
    if sys.platform != "darwin":
        return None, None
    r = RusageV4()
    if ctypes.CDLL(None).proc_pid_rusage(pid, 4, ctypes.byref(r)) != 0:
        return None, None
    return r.v[29], r.v[30]


def run_once(binary, cwd):
    t0 = time.perf_counter()
    p = subprocess.Popen([binary], cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    # read both pipes without deadlock (outputs are small, stderr is rare)
    sel = selectors.DefaultSelector()
    sel.register(p.stdout, selectors.EVENT_READ, "out")
    sel.register(p.stderr, selectors.EVENT_READ, "err")
    bufs = {"out": [], "err": []}
    open_n = 2
    while open_n:
        ready = sel.select(TIMEOUT)
        if not ready:
            p.kill()
            p.wait()
            sys.exit(f"{binary}: no output and no end after {TIMEOUT} s")
        for key, _ in ready:
            data = os.read(key.fileobj.fileno(), 65536)
            if data:
                bufs[key.data].append(data)
            else:
                sel.unregister(key.fileobj)
                open_n -= 1
    sel.close()
    os.waitid(os.P_PID, p.pid, os.WEXITED | os.WNOWAIT)
    wall = time.perf_counter() - t0
    insns, cycles = counters(p.pid)
    _, status, ru = os.wait4(p.pid, 0)
    p.returncode = os.waitstatus_to_exitcode(status)
    p.stdout.close(); p.stderr.close()
    return {"wall_ms": wall * 1000, "cpu_ms": (ru.ru_utime + ru.ru_stime) * 1000, "rss": maxrss_bytes(ru),
            "insns": insns, "cycles": cycles, "code": p.returncode,
            "out": b"".join(bufs["out"]).decode("utf-8", "replace").strip(),
            "err": b"".join(bufs["err"]).decode("utf-8", "replace")}


def same_file(a, b):
    with open(a, "rb") as x, open(b, "rb") as y:
        return x.read() == y.read()


def workload(name, langs, a, failures):
    have = [l for l in langs if os.path.exists(os.path.join(HERE, name, "main." + EXT[l]))]
    bins = {}
    for l in have:
        b, _, err = build(name, l, a)
        if err:
            failures.append(err)
            print(err, file=sys.stderr)
        elif l == "blood-o3" and "blood" in bins and same_file(b, bins["blood"]):
            os.unlink(b)
        else:
            bins[l] = b
    if len(bins) < 2:
        failures.append(f"{name}: fewer than two languages built")
        return None
    scratch = {l: tempfile.mkdtemp(prefix=f"{name}_{l}_", dir=a.build) for l in bins}
    try:
        # the warm-up run is also the output check: a workload with a wrong answer is not timed
        first = {l: run_once(b, scratch[l]) for l, b in bins.items()}
        ref = next(iter(bins))
        bad = [l for l in bins if first[l]["code"] != 0 or first[l]["out"] != first[ref]["out"]]
        for l in bad:
            failures.append(f"WRONG RESULT {name}/{l}: exit {first[l]['code']}, expected what {ref} prints\n"
                            f"--- {ref}\n{first[ref]['out'][:500]}\n--- {l}\n{first[l]['out'][:500]}\n{first[l]['err'][-1000:]}")
            print(failures[-1], file=sys.stderr)
        if bad:
            return None
        runs = {l: [] for l in bins}
        for rep in range(a.reps):
            for l in (list(bins) if rep % 2 == 0 else list(bins)[::-1]):
                r = run_once(bins[l], scratch[l])
                if r["code"] != 0 or r["out"] != first[ref]["out"]:
                    sys.exit(f"{name}/{l}: repetition {rep} failed (exit {r['code']}) or printed something else\n{r['err'][-1000:]}")
                runs[l].append(r)
    finally:
        for d in scratch.values():
            shutil.rmtree(d, ignore_errors=True)
    builds = None
    if a.build_reps:
        builds, err = measure_builds(name, list(bins), a)
        if err:
            failures.append(err)
            print(err, file=sys.stderr)
    out = {}
    for l, rs in runs.items():
        med = lambda k: statistics.median(r[k] for r in rs)
        out[l] = {"cpu_median_ms": round(med("cpu_ms"), 3), "cpu_min_ms": round(min(r["cpu_ms"] for r in rs), 3),
                  "median_ms": round(med("wall_ms"), 3), "min_ms": round(min(r["wall_ms"] for r in rs), 3),
                  "cpu_samples_ms": [round(r["cpu_ms"], 3) for r in rs], "samples_ms": [round(r["wall_ms"], 3) for r in rs],
                  "peak_rss_bytes": max(r["rss"] for r in rs), "binary_bytes": os.path.getsize(bins[l])}
        if rs[0]["insns"]:
            out[l]["instructions"] = int(med("insns"))
            out[l]["cycles"] = int(med("cycles"))
        if builds:
            out[l]["build"] = builds[l]
    print(f"{name}: " + " ".join(f"{l}={v['cpu_median_ms']:.0f}ms" for l, v in out.items()) + " CPU", flush=True)
    return {"output": first[ref]["out"], "langs": out}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--clack", default="clack")
    ap.add_argument("--blood", default="blood")
    ap.add_argument("--only", default="")
    ap.add_argument("--reps", type=int, default=7)
    ap.add_argument("--build-reps", type=int, default=0, help="also time building, this many times (Go rebuilds its library each time)")
    ap.add_argument("--langs", default=",".join(l for l in ALL_LANGS))
    ap.add_argument("--build-dir", default=os.path.join(HERE, "build"))
    ap.add_argument("--out", default="")
    a = ap.parse_args()
    if a.reps < 1:
        sys.exit("--reps must be at least 1")
    for k in ("clack", "blood"):
        v = getattr(a, k)
        setattr(a, k, os.path.abspath(v) if os.sep in v else (shutil.which(v) or v))
    a.build = os.path.abspath(a.build_dir)
    a.cache = os.path.join(a.build, "cache")
    a.out = a.out or os.path.join(a.build, "results.json")
    langs = [l for l in a.langs.split(",") if l]
    for l in langs:
        if l not in EXT:
            sys.exit(f"unknown language {l}")
    if any(l.startswith("blood") for l in langs) and not shutil.which(a.blood):
        print(f"blood is not at {a.blood}: running without it (--blood PATH)", file=sys.stderr)
        langs = [l for l in langs if not l.startswith("blood")]
    names = sorted(d for d in os.listdir(HERE)
                   if os.path.isdir(os.path.join(HERE, d)) and not d.startswith((".", "_", "build"))
                   and any(os.path.exists(os.path.join(HERE, d, "main." + e)) for e in EXT.values()))
    if a.only:
        want = [x for x in a.only.split(",") if x]
        missing = [w for w in want if w not in names]
        if missing:
            sys.exit(f"unknown workload(s): {missing}")
        names = want
    os.makedirs(a.build, exist_ok=True)
    shutil.rmtree(a.cache, ignore_errors=True)  # nothing built before counts
    os.makedirs(a.cache)
    load = os.getloadavg()
    results, failures = {}, []
    try:
        for name in names:
            r = workload(name, langs, a, failures)
            if r:
                results[name] = r
    finally:
        shutil.rmtree(a.cache, ignore_errors=True)
        shutil.rmtree(os.path.join(a.build, "src"), ignore_errors=True)
    with open(a.out, "w") as f:
        json.dump({"reps": a.reps, "build_reps": a.build_reps, "platform": platform.platform(), "load_before": load, "load_after": os.getloadavg(),
                   "tools": {l: tool(l, a) for l in langs},
                   "commands": {l: " ".join(os.path.basename(x) if os.sep in x and "main." not in x else x for x in build_cmd(l, "main." + EXT[l], "PROGRAM", a)) for l in langs},
                   "checks": {l: CHECKS[l] for l in langs}, "results": results}, f, indent=1)
    shutil.rmtree(a.cache, ignore_errors=True)
    print_tables(results, langs)
    print(f"\n{a.out}")
    if failures:
        print(f"\n{len(failures)} FAILURE(S):", file=sys.stderr)
        for f in failures:
            print(f.splitlines()[0], file=sys.stderr)
        sys.exit(1)


def print_tables(results, langs):
    print("\nChecks in the programs that were timed:")
    for l in langs:
        print(f"  {l:9s}{CHECKS[l]}")
    rows = []
    for name, r in results.items():
        L = r["langs"]
        others = {l: v["cpu_median_ms"] for l, v in L.items() if l != "clack"}
        if "clack" not in L or not others:
            continue
        best = min(others, key=others.get)
        rows.append((L["clack"]["cpu_median_ms"] / others[best], name, best, L))
    rows.sort(key=lambda x: -x[0])

    def table(title, cell, tail=lambda *_: ""):
        print(f"\n{title}\n{'workload':14s}" + "".join(f"{l:>10s}" for l in langs))
        for ratio, name, best, L in rows:
            print(f"{name:14s}" + "".join(f"{cell(L[l]) if l in L and cell(L[l]) is not None else '-':>10}" for l in langs) + tail(ratio, best))

    ms = lambda k: lambda v: f"{v[k]:.1f}"
    table("CPU time (user + system), median ms; then Clack / best other (above 1 = Clack slower)", ms("cpu_median_ms"),
          lambda ratio, best: f"  {ratio:5.2f}x  {best}")
    table("Wall time, median ms", ms("median_ms"))
    if any("instructions" in v for _, _, _, L in rows for v in L.values()):
        table("Instructions, millions", lambda v: f"{v['instructions'] / 1e6:.0f}" if "instructions" in v else None)
        table("Cycles, millions", lambda v: f"{v['cycles'] / 1e6:.0f}" if "cycles" in v else None)
    table("Peak memory, MiB", lambda v: f"{v['peak_rss_bytes'] / 1048576:.1f}")
    table("Program size, KiB", lambda v: f"{v['binary_bytes'] / 1024:.0f}")
    for kind, title in (("empty_cache", "Build with an empty cache"), ("after_edit", "Build after a one-line change")):
        if any("build" in v for _, _, _, L in rows for v in L.values()):
            for m, what in (("cpu_s", "CPU ms"), ("wall_s", "wall ms")):
                table(f"{title}, {what}", lambda v: f"{v['build'][kind][m] * 1000:.0f}" if "build" in v else None)
    behind = [r for r in rows if r[0] > TIE]
    close = [r for r in rows if 1 / TIE <= r[0] <= TIE]
    print(f"\nOn CPU time Clack is first in {len(rows) - len(behind) - len(close)} of {len(rows)}, "
          f"level with the best (within {round((TIE - 1) * 100)}%) in {len(close)}, behind in {len(behind)}.")
    for ratio, name, best, _ in behind:
        print(f"  behind: {name} {ratio:.2f}x {best}")


if __name__ == "__main__":
    main()
