#!/usr/bin/env python3
"""Fair package-manager benchmark harness. See README.md.

  ./run_pkgbench.py --managers cargo,go,npm,pnpm,uv,bun --scenarios cold,warm --reps 10 --latency-ms 0
"""
import argparse, http.client, json, os, platform, resource, signal, statistics, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import graph as G
import managers as M


def http_json(port, path):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    c.request("GET", path)
    return json.loads(c.getresponse().read())


def start_server(work, latency, seed):
    pf = os.path.join(work, "server.port")
    if os.path.exists(pf):
        os.remove(pf)
    log = open(os.path.join(work, "server.log"), "w")
    p = subprocess.Popen([sys.executable, os.path.join(HERE, "server.py"), "--port", "0", "--portfile", pf, "--latency-ms", str(latency), "--seed", str(seed)],
                         stdout=log, stderr=log, start_new_session=True)
    t0 = time.time()
    while not os.path.exists(pf):
        if p.poll() is not None or time.time() - t0 > 120:
            raise RuntimeError("server failed to start, see work/server.log")
        time.sleep(0.1)
    return p, int(open(pf).read())


def stop_server(p):
    if p is None or p.poll() is not None:
        return
    for sig in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.killpg(p.pid, sig)
            p.wait(10)
            return
        except (ProcessLookupError, subprocess.TimeoutExpired):
            pass


def machine():
    def sysctl(k):
        try:
            return subprocess.run(["sysctl", "-n", k], capture_output=True, text=True).stdout.strip()
        except Exception:
            return "?"
    return {"platform": platform.platform(), "cpu": sysctl("machdep.cpu.brand_string"), "ncpu": os.cpu_count(),
            "mem_bytes": sysctl("hw.memsize"), "python": sys.version.split()[0], "loadavg_start": os.getloadavg(),
            "filesystem_note": "work dir on the user's APFS volume (clonefile/hardlink capable)"}


def table(res, managers, scenarios, key="median_s"):
    w = max(len(m) for m in managers) + 1
    lines = ["| manager | " + " | ".join(scenarios) + " |", "|---|" + "---:|" * len(scenarios)]
    for m in managers:
        lines.append(f"| {m} | " + " | ".join(f"{res[s][m][key]:.3f}" if m in res.get(s, {}) else "-" for s in scenarios) + " |")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--managers", default=",".join(M.DEFAULT))
    ap.add_argument("--scenarios", default=",".join(M.SCENARIOS))
    ap.add_argument("--reps", type=int, default=10)
    ap.add_argument("--latency-ms", type=float, default=0)
    ap.add_argument("--seed", type=int, default=G.SEED)
    ap.add_argument("--out", default=os.path.join(HERE, "results.json"))
    ap.add_argument("--work", default=os.path.join(HERE, "work"))
    ap.add_argument("--skip-selftest", action="store_true")
    a = ap.parse_args()
    names = a.managers.split(",")
    scs = a.scenarios.split(",")
    for s in scs:
        if s not in M.SCENARIOS: sys.exit(f"unknown scenario {s}")
    for n in names:
        if n not in M.MANAGERS: sys.exit(f"unknown manager {n}")
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    out = {"args": vars(a), "machine": machine(), "seed": a.seed}
    srv = None
    try:
        if not a.skip_selftest:
            import server
            print("server self-test ...", flush=True)
            out["server_selftest"] = server.selftest(secs=3)
        srv, port = start_server(work, a.latency_ms, a.seed)
        g = G.build_graph(a.seed)
        ctx = M.Ctx(work, port, g)
        mgrs = [M.MANAGERS[n](ctx) for n in names]
        out["tool_versions"] = {m.name: m.version() for m in mgrs}
        print("versions:", out["tool_versions"], flush=True)
        res = {}
        for sc in scs:
            print(f"== {sc}", flush=True)
            samples = {m.name: [] for m in mgrs}
            for rep in range(a.reps):
                order = mgrs[rep % len(mgrs):] + mgrs[:rep % len(mgrs)]      # rotate start so no manager always goes first
                for m in order:
                    m.prep(sc)
                    http_json(port, "/_reset")
                    r0 = resource.getrusage(resource.RUSAGE_CHILDREN)
                    t0 = time.perf_counter()
                    for c in m.cmd(sc):
                        p = subprocess.run(c, cwd=m.proj, env=m.env(), capture_output=True, text=True)
                        if p.returncode:
                            raise RuntimeError(f"[{m.name}/{sc}] {' '.join(c)} exit {p.returncode}\n{p.stdout[-1500:]}\n{p.stderr[-2500:]}")
                    dt = time.perf_counter() - t0
                    r1 = resource.getrusage(resource.RUSAGE_CHILDREN)
                    st = http_json(port, "/_stats")
                    m.check(sc)
                    m.after(sc)
                    samples[m.name].append({"s": dt, "cpu_s": (r1.ru_utime - r0.ru_utime) + (r1.ru_stime - r0.ru_stime),
                                            "requests": st["requests"], "bytes": st["bytes"]})
                    print(f"  rep {rep + 1}/{a.reps} {m.name:6s} {dt:7.3f}s  req={st['requests']}", flush=True)
            res[sc] = {}
            for m in mgrs:
                S = samples[m.name]
                res[sc][m.name] = {"median_s": statistics.median(x["s"] for x in S), "min_s": min(x["s"] for x in S),
                                   "max_s": max(x["s"] for x in S), "cpu_median_s": statistics.median(x["cpu_s"] for x in S),
                                   "requests": S[-1]["requests"], "bytes": S[-1]["bytes"], "samples_s": [x["s"] for x in S],
                                   "commands": [" ".join(c) for c in m.cmd(sc)]}
        out["results"] = res
        out["machine"]["loadavg_end"] = os.getloadavg()
        with open(a.out, "w") as f:
            json.dump(out, f, indent=2)
        print(f"\nlatency {a.latency_ms} ms, reps {a.reps}: median seconds")
        print(table(res, names, scs))
        print("\nmin seconds")
        print(table(res, names, scs, "min_s"))
        print("\nrequests per run (to the registry)")
        print(table(res, names, scs, "requests").replace(".000", ""))
        print(f"\nwrote {a.out}")
    finally:
        stop_server(srv)


if __name__ == "__main__":
    main()
