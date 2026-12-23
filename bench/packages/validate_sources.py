#!/usr/bin/env python3
"""One-off proof that the generated sources are valid: cargo check / go build / python compileall / node --check
of the whole 200-package graph (not part of the benchmark)."""
import os, subprocess, sys, glob
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import graph as G, managers as M, run_pkgbench as R

work = os.path.join(HERE, "work"); os.makedirs(work, exist_ok=True)
srv, port = R.start_server(work, 0, G.SEED)
try:
    ctx = M.Ctx(work, port, G.build_graph())
    c = M.Cargo(ctx); c.ensure_cache(); c.reset(True); c.sh(c.cmd("cold_locked")[0])
    main = os.path.join(c.proj, "src", "main.rs")
    open(main, "w").write("".join(f"use {n} as _;\n" for n, _ in ctx.graph["app"]["deps"]) + "fn main() {}\n")
    p = c.sh([c.exe, "check", "--offline", "--locked"]); print("cargo check ok:", p.stderr.strip().splitlines()[-1])
    g = M.Go(ctx); g.ensure_cache(); g.reset(True); g.sh(g.cmd("cold_locked")[0])
    p = g.sh(["go", "build", "./..."]); print("go build ok", p.stderr.strip()[-200:])
    p = g.sh(["go", "vet", "./..."], check=False); print("go vet rc", p.returncode)
    u = M.Uv(ctx); u.ensure_cache(); u.reset(True); u.sh(u.cmd("cold_locked")[0])
    sp = glob.glob(os.path.join(u.proj, ".venv/lib/python*/site-packages"))[0]
    py = os.path.join(u.proj, ".venv/bin/python")
    u.sh([py, "-c", "import pkg199, pkg000.m11; print('uv import ok')"]); u.sh([py, "-m", "compileall", "-q", sp]); print("py compileall ok")
    n = M.Npm(ctx); n.ensure_cache(); n.reset(True); n.sh(n.cmd("cold_locked")[0])
    d = os.path.join(n.proj, "node_modules"); bad = 0
    for pk in os.listdir(d):
        if pk.startswith("pkg"):
            for f in os.listdir(os.path.join(d, pk)):
                if f.endswith(".js") and subprocess.run(["node", "--check", os.path.join(d, pk, f)]).returncode: bad += 1
    print("node --check bad files:", bad)
finally:
    R.stop_server(srv)
