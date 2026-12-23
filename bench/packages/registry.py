"""Pre-generates every response (all four ecosystem protocols) as in-memory bytes.

build_routes(graph, base) -> {path: (content_type, body, immutable)}
  base = "http://127.0.0.1:PORT"
  PyPI JSON variants are stored under  path + "\0json"  (HTML under plain path).

EXTRA_PROTOCOLS hook: register a function  f(graph, base) -> {path: (ctype, body, immutable)}
under a name; its paths are merged as-is. The Clack adapter uses this to publish
its own registry from the same graph (see managers.ClackManager).
"""
import base64, gzip, hashlib, io, json, tarfile, zipfile
import graph as G

EXTRA_PROTOCOLS = {}


def _clack(g, base):
    """Clack's registry (clack/docs/packages.md): names, index/<name>, bundles/<name>-<version>.clackpkg."""
    R, packs, names = {}, G.all_packages(g), ["clack-registry 1\n"]
    for name in sorted(packs):
        lines = ["clack-index 1\n"]
        for ver in reversed(g["versions"]):
            deps = packs[name]["versions"][ver]["deps"]
            toml = f'[package]\nname = "{name}"\nversion = "{ver}"\ndescription = "Benchmark package"\n\n[dependencies]\n' + "".join(f'{d} = "{m}"\n' for d, m in deps)
            files = sorted([("clack.toml", toml.encode())] + [(path[:-3] + ".clack", b) for path, b in G.render(g, name, ver, "rs") if path.endswith(".rs")])
            body = ("clack-package 1\n" + "".join(f"{len(b)} {path}\n" for path, b in files) + "\n").encode() + b"".join(b for _, b in files)
            R[f"/clack/bundles/{name}-{ver}.clackpkg"] = ("application/octet-stream", body, True)
            lines.append(f"{ver} {_sha('sha256', body)} {len(body)}" + "".join(f" {d}={m}" for d, m in deps) + "\n")
        index = "".join([*lines, f". {len(lines) - 1}\n"]).encode()
        R[f"/clack/index/{name}"] = ("text/plain; charset=utf-8", index, False)
        ver, sha, size, *needs = lines[1].split()
        assert ver == G.LATEST
        names.append(" ".join([name, ver, sha, size, _sha('sha256', index)[:32], *needs]) + " : Benchmark package\n")
    names.append(f". {len(names) - 1}\n")
    R["/clack/names"] = ("text/plain; charset=utf-8", "".join(names).encode(), False)
    return R


EXTRA_PROTOCOLS["clack"] = _clack


def _sha(h, b):
    return hashlib.new(h, b).hexdigest()


def targz(prefix, files):
    raw = io.BytesIO()
    with gzip.GzipFile(fileobj=raw, mode="wb", mtime=0, compresslevel=6) as gz:
        with tarfile.open(fileobj=gz, mode="w", format=tarfile.USTAR_FORMAT) as tf:
            for p, b in files:
                ti = tarfile.TarInfo(f"{prefix}/{p}")
                ti.size, ti.mtime, ti.mode, ti.uid, ti.gid = len(b), 0, 0o644, 0, 0
                tf.addfile(ti, io.BytesIO(b))
    return raw.getvalue()


def zipb(files):
    raw = io.BytesIO()
    with zipfile.ZipFile(raw, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for p, b in files:
            zi = zipfile.ZipInfo(p, (1980, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            z.writestr(zi, b)
    return raw.getvalue()


def cargo_index_path(name):
    n = len(name)
    return f"{n}/{name}" if n <= 2 else (f"3/{name[0]}/{name}" if n == 3 else f"{name[:2]}/{name[2:4]}/{name}")


def req(m):
    return f"^{m}"


def build_routes(g, base):
    R = {}
    ART = "public, max-age=31536000, immutable"
    pk = G.all_packages(g)
    pre = g["go_prefix"]
    # ---------------- npm
    for name, p in pk.items():
        versions, time_ = {}, {}
        for vi, v in enumerate(g["versions"]):
            deps = {d: req(m) for d, m in p["versions"][v]["deps"]}
            pj = {"name": name, "version": v, "main": "index.js", "license": "MIT"}
            if deps:
                pj["dependencies"] = deps
            files = G.render(g, name, v, "js") + [("package.json", json.dumps(pj, indent=2).encode() + b"\n")]
            tgz = targz("package", files)
            fn = f"{name}-{v}.tgz"
            R[f"/npm/{name}/-/{fn}"] = ("application/octet-stream", tgz, True)
            meta = dict(pj)
            meta["_id"] = f"{name}@{v}"
            meta["dist"] = {"tarball": f"{base}/npm/{name}/-/{fn}", "shasum": _sha("sha1", tgz),
                            "integrity": "sha512-" + base64.b64encode(hashlib.sha512(tgz).digest()).decode(),
                            "fileCount": len(files), "unpackedSize": sum(len(b) for _, b in files)}
            versions[v] = meta
            time_[v] = f"2024-01-0{vi + 1}T00:00:00.000Z"
        doc = {"_id": name, "name": name, "dist-tags": {"latest": g["versions"][-1]}, "versions": versions,
               "time": time_, "modified": "2024-02-01T00:00:00.000Z"}
        R[f"/npm/{name}"] = ("application/json", json.dumps(doc, separators=(",", ":")).encode(), False)
    # ---------------- cargo sparse registry
    R["/cargo/index/config.json"] = ("application/json", json.dumps({"dl": f"{base}/cargo/dl", "api": None}).encode(), False)
    for name, p in pk.items():
        lines = []
        for v in g["versions"]:
            deps = p["versions"][v]["deps"]
            toml = f'[package]\nname = "{name}"\nversion = "{v}"\nedition = "2021"\nlicense = "MIT"\n'
            for d, m in deps:
                toml += f'\n[dependencies.{d}]\nversion = "{req(m)}"\n'
            files = G.render(g, name, v, "rs") + [("Cargo.toml", toml.encode())]
            crate = targz(f"{name}-{v}", files)
            R[f"/cargo/dl/{name}/{v}/download"] = ("application/gzip", crate, True)
            lines.append(json.dumps({
                "name": name, "vers": v, "cksum": _sha("sha256", crate), "features": {}, "yanked": False, "links": None,
                "v": 2, "rust_version": None,
                "deps": [{"name": d, "req": req(m), "features": [], "optional": False, "default_features": True,
                          "target": None, "kind": "normal"} for d, m in deps]}, separators=(",", ":")))
        R["/cargo/index/" + cargo_index_path(name)] = ("text/plain", ("\n".join(lines) + "\n").encode(), False)
    # ---------------- GOPROXY
    for name, p in pk.items():
        mod = f"{pre}/{name}"
        for vi, v in enumerate(g["versions"]):
            gm = f"module {mod}\n\ngo 1.21\n"
            if p["versions"][v]["deps"]:
                gm += "\nrequire (\n" + "".join(f"\t{pre}/{d} v{m}\n" for d, m in p["versions"][v]["deps"]) + ")\n"
            gm = gm.encode()
            files = [(f"{mod}@v{v}/{pth}", b) for pth, b in G.render(g, name, v, "go")] + [(f"{mod}@v{v}/go.mod", gm)]
            R[f"/go/{mod}/@v/v{v}.zip"] = ("application/zip", zipb(files), True)
            R[f"/go/{mod}/@v/v{v}.mod"] = ("text/plain; charset=utf-8", gm, True)
            info = json.dumps({"Version": f"v{v}", "Time": f"2024-01-0{vi + 1}T00:00:00Z"}).encode()
            R[f"/go/{mod}/@v/v{v}.info"] = ("application/json", info, True)
        R[f"/go/{mod}/@v/list"] = ("text/plain; charset=utf-8", "".join(f"v{v}\n" for v in g["versions"]).encode(), False)
        R[f"/go/{mod}/@latest"] = ("application/json", json.dumps({"Version": f"v{g['versions'][-1]}", "Time": "2024-01-05T00:00:00Z"}).encode(), False)
    # ---------------- PyPI simple (PEP 503 html, PEP 691 json, PEP 658 metadata)
    names = sorted(pk)
    R["/pypi/simple/"] = ("text/html; charset=utf-8", ("<!DOCTYPE html><html><body>" + "".join(f'<a href="/pypi/simple/{n}/">{n}</a>\n' for n in names) + "</body></html>").encode(), False)
    R["/pypi/simple/\0json"] = ("application/vnd.pypi.simple.v1+json", json.dumps({"meta": {"api-version": "1.1"}, "projects": [{"name": n} for n in names]}).encode(), False)
    for name, p in pk.items():
        jfiles, hrefs = [], []
        for vi, v in enumerate(g["versions"]):
            meta = f"Metadata-Version: 2.1\nName: {name}\nVersion: {v}\nRequires-Python: >=3.8\n"
            for d, m in p["versions"][v]["deps"]:
                meta += f"Requires-Dist: {d}<2,>={m}\n"
            meta = meta.encode()
            di = f"{name}-{v}.dist-info"
            files = G.render(g, name, v, "py") + [(f"{di}/METADATA", meta), (f"{di}/WHEEL", b"Wheel-Version: 1.0\nGenerator: pkgbench\nRoot-Is-Purelib: true\nTag: py3-none-any\n")]
            rec = "".join(f"{pth},sha256={base64.urlsafe_b64encode(hashlib.sha256(b).digest()).decode().rstrip('=')},{len(b)}\n" for pth, b in files) + f"{di}/RECORD,,\n"
            whl = zipb(files + [(f"{di}/RECORD", rec.encode())])
            fn = f"{name}-{v}-py3-none-any.whl"
            url = f"{base}/pypi/files/{fn}"
            R[f"/pypi/files/{fn}"] = ("application/octet-stream", whl, True)
            R[f"/pypi/files/{fn}.metadata"] = ("application/octet-stream", meta, True)
            hs, ms = _sha("sha256", whl), _sha("sha256", meta)
            jfiles.append({"filename": fn, "url": url, "hashes": {"sha256": hs}, "requires-python": ">=3.8", "size": len(whl),
                           "upload-time": f"2024-01-0{vi + 1}T00:00:00.000000Z", "core-metadata": {"sha256": ms}, "yanked": False})
            hrefs.append(f'<a href="{url}#sha256={hs}" data-requires-python="&gt;=3.8" data-core-metadata="sha256={ms}">{fn}</a><br/>\n')
        R[f"/pypi/simple/{name}/"] = ("text/html; charset=utf-8", ("<!DOCTYPE html><html><head><meta name=\"pypi:repository-version\" content=\"1.1\"></head><body>" + "".join(hrefs) + "</body></html>").encode(), False)
        R[f"/pypi/simple/{name}/\0json"] = ("application/vnd.pypi.simple.v1+json", json.dumps({"meta": {"api-version": "1.1"}, "name": name, "files": jfiles, "versions": g["versions"]}, separators=(",", ":")).encode(), False)
    for fn in EXTRA_PROTOCOLS.values():
        R.update(fn(g, base))
    return R
