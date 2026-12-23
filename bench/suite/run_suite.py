#!/usr/bin/env python3
"""Cross-language run-time benchmark harness (standard library only).

  run_suite.py [--clack PATH] [--only a,b] [--reps N] [--langs c,rust,go,swift,clack]

Builds every workload folder (main.c, main.rs, main.go, main.swift, main.clack) in
release mode, checks all outputs are identical, then times each binary with the
languages interleaved inside every repetition. Wall time comes from the parent
clock around fork/exec/wait4; peak memory from the wait4 rusage.
"""
import argparse, json, os, platform, shutil, statistics, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
ALL_LANGS = ["c", "rust", "go", "swift", "clack"]
EXT = {"c": "c", "rust": "rs", "go": "go", "swift": "swift", "clack": "clack"}
TIMEOUT = 120


def build_cmd(lang, src, out, clack):
    if lang == "c":
        return ["clang", "-O3", "-o", out, src, "-lm"]
    if lang == "rust":
        return ["rustc", "-O", "-o", out, src]
    if lang == "go":
        return ["go", "build", "-o", out, src]
    if lang == "swift":
        return ["swiftc", "-O", "-o", out, src]
    if lang == "clack":
        return [clack, "build", "--release", "-o", out, src]
    raise ValueError(lang)


def tool(lang, clack):
    ask = {"c": ["clang", "--version"], "rust": ["rustc", "--version"], "go": ["go", "version"], "swift": ["swiftc", "--version"], "clack": [clack, "--version"]}[lang]
    p = subprocess.run(ask, capture_output=True, text=True)
    return ((p.stdout or p.stderr).splitlines() or ["?"])[0]


def build(name, lang, clack, outdir):
    src = os.path.join(HERE, name, "main." + EXT[lang])
    out = os.path.join(outdir, f"{name}.{lang}")
    cmd = build_cmd(lang, src, out, clack)
    env = dict(os.environ)
    env.setdefault("GOFLAGS", "-mod=mod")
    t0 = time.perf_counter()
    p = subprocess.run(cmd, cwd=outdir, capture_output=True, text=True, env=env)
    dt = time.perf_counter() - t0
    if p.returncode != 0:
        return None, dt, f"BUILD FAILED {lang}/{name}: {' '.join(cmd)}\n{p.stdout}{p.stderr}"
    return out, dt, None


def maxrss_bytes(ru):
    # ru_maxrss: bytes on macOS, KiB on Linux
    return ru.ru_maxrss if sys.platform == "darwin" else ru.ru_maxrss * 1024


def run_once(binary, cwd):
    t0 = time.perf_counter()
    p = subprocess.Popen([binary], cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    # read both pipes without deadlock (outputs are small, stderr is rare)
    import selectors
    sel = selectors.DefaultSelector()
    sel.register(p.stdout, selectors.EVENT_READ, "out")
    sel.register(p.stderr, selectors.EVENT_READ, "err")
    bufs = {"out": [], "err": []}
    open_n = 2
    while open_n:
        for key, _ in sel.select(TIMEOUT):
            data = os.read(key.fileobj.fileno(), 65536)
            if data:
                bufs[key.data].append(data)
            else:
                sel.unregister(key.fileobj)
                open_n -= 1
    sel.close()
    _, status, ru = os.wait4(p.pid, 0)
    wall = time.perf_counter() - t0
    p.returncode = 0  # reaped manually; avoid Popen's own wait
    p.stdout.close(); p.stderr.close()
    code = os.waitstatus_to_exitcode(status)
    return (wall, maxrss_bytes(ru), code,
            b"".join(bufs["out"]).decode("utf-8", "replace"),
            b"".join(bufs["err"]).decode("utf-8", "replace"))


def fmt_ms(x):
    return f"{x:9.1f}" if x is not None else "        -"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clack", default="clack")
    ap.add_argument("--only", default="")
    ap.add_argument("--reps", type=int, default=7)
    ap.add_argument("--langs", default=",".join(ALL_LANGS))
    ap.add_argument("--out", default=os.path.join(HERE, "build", "results.json"))
    a = ap.parse_args()
    a.clack = os.path.abspath(a.clack) if os.sep in a.clack else a.clack
    langs = [l for l in a.langs.split(",") if l]
    for l in langs:
        if l not in EXT:
            sys.exit(f"unknown language {l}")
    names = sorted(d for d in os.listdir(HERE)
                   if os.path.isdir(os.path.join(HERE, d)) and not d.startswith((".", "_", "build"))
                   and any(os.path.exists(os.path.join(HERE, d, "main." + e)) for e in EXT.values()))
    if a.only:
        want = [x for x in a.only.split(",") if x]
        missing = [w for w in want if w not in names]
        if missing:
            sys.exit(f"unknown workload(s): {missing}")
        names = want
    outdir = os.path.join(HERE, "build")
    os.makedirs(outdir, exist_ok=True)
    results, failures = {}, []
    for name in names:
        have = [l for l in langs if os.path.exists(os.path.join(HERE, name, "main." + EXT[l]))]
        bins, builds = {}, {}
        for l in have:
            b, dt, err = build(name, l, a.clack, outdir)
            if err:
                failures.append(err)
                print(err, file=sys.stderr)
                continue
            bins[l] = b
            builds[l] = round(dt, 2)
        if len(bins) < 2:
            failures.append(f"{name}: fewer than two languages built")
            continue
        scratch = {l: tempfile.mkdtemp(prefix=f"bench_{name}_{l}_") for l in bins}
        outputs, ok = {}, True
        try:
            # warm-up run doubles as the output check
            for l, b in bins.items():
                _, _, code, out, err = run_once(b, scratch[l])
                if code != 0:
                    failures.append(f"{name}/{l}: exit {code}\n{err[-2000:]}")
                    print(failures[-1], file=sys.stderr)
                    ok = False
                outputs[l] = out
            if not ok:
                bins = {l: b for l, b in bins.items() if os.path.exists(b) and outputs.get(l) is not None and l not in
                        [f.split("/")[1].split(":")[0] for f in failures if f.startswith(name + "/")]}
            ref_l = next(iter(bins))
            for l in bins:
                if outputs[l].strip() != outputs[ref_l].strip():
                    msg = (f"OUTPUT MISMATCH in {name}: {l} differs from {ref_l}\n"
                           f"--- {ref_l}\n{outputs[ref_l][:500]}\n--- {l}\n{outputs[l][:500]}")
                    failures.append(msg)
                    print(msg, file=sys.stderr)
                    ok = False
            if not ok:
                continue
            times = {l: [] for l in bins}
            mems = {l: [] for l in bins}
            for rep in range(a.reps):
                order = list(bins)
                if rep % 2:
                    order.reverse()
                for l in order:
                    wall, mem, code, out, err = run_once(bins[l], scratch[l])
                    if code != 0 or out.strip() != outputs[ref_l].strip():
                        msg = f"{name}/{l}: rep {rep} failed (exit {code}) or output changed\n{err[-1000:]}"
                        failures.append(msg)
                        print(msg, file=sys.stderr)
                        sys.exit(1)
                    times[l].append(wall * 1000)
                    mems[l].append(mem)
            results[name] = {
                "output": outputs[ref_l].strip(),
                "build_s": builds,
                "langs": {l: {"median_ms": statistics.median(times[l]), "min_ms": min(times[l]),
                              "samples_ms": times[l], "peak_rss_bytes": max(mems[l])} for l in bins},
            }
            row = " ".join(f"{l}={statistics.median(times[l]):.0f}ms" for l in bins)
            print(f"{name}: {row}", flush=True)
        finally:
            for d in scratch.values():
                shutil.rmtree(d, ignore_errors=True)
    with open(a.out, "w") as f:
        json.dump({"reps": a.reps, "platform": platform.platform(), "tools": {l: tool(l, a.clack) for l in langs}, "results": results}, f, indent=1)
    print_table(results, langs)
    if failures:
        print(f"\n{len(failures)} FAILURE(S):", file=sys.stderr)
        for f in failures:
            print(f.splitlines()[0], file=sys.stderr)
        sys.exit(1)


def print_table(results, langs):
    rows = []
    for name, r in results.items():
        L = r["langs"]
        others = {l: v for l, v in L.items() if l != "clack"}
        if "clack" not in L or not others:
            continue
        best_l = min(others, key=lambda l: others[l]["median_ms"])
        ratio = L["clack"]["median_ms"] / others[best_l]["median_ms"]
        mem_best = min(v["peak_rss_bytes"] for v in others.values())
        mratio = L["clack"]["peak_rss_bytes"] / mem_best
        rows.append((ratio, name, best_l, L, mratio))
    rows.sort(reverse=True)
    cols = [l for l in langs]
    print("\nWall time, median ms (min in brackets omitted; see results.json). Ratio = clack / best other (>1 = Clack slower)")
    print(f"{'workload':14s}" + "".join(f"{l:>10s}" for l in cols) + f"{'ratio':>8s}  best   mem-ratio")
    for ratio, name, best_l, L, mratio in rows:
        line = f"{name:14s}" + "".join(fmt_ms(L[l]["median_ms"]) + " " if l in L else "         - " for l in cols)
        print(f"{line}{ratio:7.2f}x  {best_l:6s} {mratio:6.2f}x")
    print("\nPeak RSS, MiB")
    print(f"{'workload':14s}" + "".join(f"{l:>10s}" for l in cols))
    for ratio, name, best_l, L, mratio in rows:
        print(f"{name:14s}" + "".join((f"{L[l]['peak_rss_bytes']/1048576:9.1f} " if l in L else "         - ") for l in cols))


if __name__ == "__main__":
    main()
