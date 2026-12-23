#!/usr/bin/env python3
"""Local multi-ecosystem registry: cargo sparse, GOPROXY, npm, PyPI simple (+ Clack hook).

Everything is generated before serving and held in memory as complete HTTP
responses (status line + headers + body), so a request costs one dict lookup
and one send. HTTP/1.1 keep-alive, ETag / If-None-Match -> 304, --latency-ms
per request. Control endpoints: /_stats /_reset /_paths.

  python3 server.py --port 0 --portfile P [--latency-ms N] [--seed S]
  python3 server.py --selftest            # throughput proof (client in other processes)
"""
import argparse, hashlib, json, os, select, socket, socketserver, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import graph as G
import registry

META_CC = "no-cache"                                   # always revalidate (ETag -> 304)
ART_CC = "public, max-age=31536000, immutable"

_own = threading.local()


def exact_sleep(s):
    """macOS stretches time.sleep(0.02) of a background process to 80 ms; a critical kernel timer is exact."""
    if not hasattr(select, "kqueue"):
        return time.sleep(s)
    if not hasattr(_own, "kq"):
        _own.kq = select.kqueue()
    NOTE_CRITICAL, NOTE_USECONDS = 0x20, 0x2
    _own.kq.control([select.kevent(1, select.KQ_FILTER_TIMER, select.KQ_EV_ADD | select.KQ_EV_ONESHOT, NOTE_CRITICAL | NOTE_USECONDS, int(s * 1e6))], 1)


class Routes:
    def __init__(self, g, base):
        self.table = {}
        for path, (ctype, body, immutable) in registry.build_routes(g, base).items():
            etag = '"' + hashlib.sha1(body).hexdigest() + '"'
            cc = ART_CC if immutable else META_CC
            vary = "Vary: Accept\r\n" if path.startswith("/pypi/simple") else ""
            h = f"Content-Type: {ctype}\r\nETag: {etag}\r\nCache-Control: {cc}\r\n{vary}"
            head200 = f"HTTP/1.1 200 OK\r\n{h}Content-Length: {len(body)}\r\n\r\n".encode()
            self.table[path] = (head200 + body, head200, f"HTTP/1.1 304 Not Modified\r\nETag: {etag}\r\nCache-Control: {cc}\r\nContent-Length: 0\r\n\r\n".encode(), etag.encode(), len(body))
        # `npm install` asks what is known to be unsafe; nothing in here is
        self.table["/npm/-/npm/v1/security/advisories/bulk"] = (b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 2\r\n\r\n{}", b"", b"", b'"none"', 2)
        self.nf = b"HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\nContent-Length: 9\r\n\r\nnot found"
        self.nf_head = self.nf[:-9]


class Handler(socketserver.StreamRequestHandler):
    rbufsize = 65536
    wbufsize = 0

    def setup(self):
        super().setup()
        self.request.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def handle(self):
        srv = self.server
        rd, sock, table = self.rfile.readline, self.request, srv.routes.table
        while True:
            try:
                line = rd(65537)
            except (ConnectionError, socket.timeout):
                return
            if not line:
                return
            parts = line.split()
            if len(parts) < 3:
                return
            method, target, ver = parts[0], parts[1].decode("latin-1"), parts[2]
            inm = accept = conn = b""
            clen = 0
            while True:
                h = rd(65537)
                if h in (b"\r\n", b"\n", b""):
                    break
                k, _, v = h.partition(b":")
                k = k.lower()
                if k == b"if-none-match":
                    inm = v.strip()
                elif k == b"accept":
                    accept = v
                elif k == b"connection":
                    conn = v.strip().lower()
                elif k == b"content-length":
                    clen = int(v)
            if clen:
                self.rfile.read(clen)
            path = target.split("?", 1)[0]
            if srv.latency:
                exact_sleep(srv.latency)
            if path.startswith("/_"):
                body = srv.control(path)
                resp = b"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: %d\r\n\r\n" % len(body) + body
                n = 0
            else:
                key = path + "\0json" if (path.startswith("/pypi/simple") and b"simple.v1+json" in accept) else path
                ent = table.get(key)
                if ent is None:
                    resp, n = (srv.routes.nf_head if method == b"HEAD" else srv.routes.nf), 0
                elif inm and ent[3] in [x.strip() for x in inm.split(b",")] or inm == b"*":
                    resp, n = ent[2], 0
                else:
                    resp, n = (ent[1], 0) if method == b"HEAD" else (ent[0], ent[4])
            try:
                sock.sendall(resp)
            except (ConnectionError, OSError):
                return
            with srv.lock:
                srv.requests += 1
                srv.bytes += n
            if conn == b"close" or (ver == b"HTTP/1.0" and conn != b"keep-alive"):
                return


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True
    request_queue_size = 512

    def __init__(self, addr, latency_ms=0):
        super().__init__(addr, Handler, bind_and_activate=False)
        self.latency = latency_ms / 1000.0
        self.lock = threading.Lock()
        self.requests = self.bytes = 0
        self.routes = None
        self.server_bind(); self.server_activate()

    def control(self, path):
        if path == "/_reset":
            with self.lock:
                self.requests = self.bytes = 0
        if path == "/_paths":
            return json.dumps({p: v[4] for p, v in self.routes.table.items() if "\0" not in p}).encode()
        return json.dumps({"requests": self.requests, "bytes": self.bytes, "latency_ms": self.latency * 1000, "routes": len(self.routes.table)}).encode()


def serve(port, portfile, latency_ms, seed):
    srv = Server(("127.0.0.1", port), latency_ms)
    port = srv.server_address[1]
    t0 = time.time()
    srv.routes = Routes(G.build_graph(seed), f"http://127.0.0.1:{port}")
    print(f"built {len(srv.routes.table)} routes, {sum(v[4] for v in srv.routes.table.values())/1e6:.1f} MB in {time.time()-t0:.1f}s", file=sys.stderr, flush=True)
    if portfile:
        with open(portfile + ".tmp", "w") as f:
            f.write(str(port))
        os.replace(portfile + ".tmp", portfile)
    ppid = os.getppid()

    def watchdog():                      # never outlive the harness, even if it is SIGKILLed
        while os.getppid() == ppid:
            time.sleep(1)
        os._exit(0)
    threading.Thread(target=watchdog, daemon=True).start()
    try:
        srv.serve_forever()
    finally:
        srv.server_close()


# ------------------------------------------------------------------ self test
def _client(port, paths, secs, out, nthreads, cond):
    import http.client, random
    res = []

    def worker(seed):
        rnd = random.Random(seed)
        c = http.client.HTTPConnection("127.0.0.1", port)
        n = nb = 0
        lat = []
        end = time.time() + secs
        etags = {}
        while time.time() < end:
            p = rnd.choice(paths)
            hdr = {}
            if cond and p in etags:
                hdr["If-None-Match"] = etags[p]
            t = time.perf_counter()
            c.request("GET", p, headers=hdr)
            r = c.getresponse()
            body = r.read()
            lat.append(time.perf_counter() - t)
            if r.getheader("ETag"):
                etags[p] = r.getheader("ETag")
            n += 1; nb += len(body)
        res.append((n, nb, lat))

    ts = [threading.Thread(target=worker, args=(i,)) for i in range(nthreads)]
    [t.start() for t in ts]; [t.join() for t in ts]
    out.put((sum(r[0] for r in res), sum(r[1] for r in res), [x for r in res for x in r[2][::10]]))


def selftest(secs=4, procs=4, threads=4):
    import multiprocessing as mp, subprocess, tempfile, http.client
    d = tempfile.mkdtemp(prefix="pkgbench-selftest-")
    pf = os.path.join(d, "port")
    sp = subprocess.Popen([sys.executable, os.path.abspath(__file__), "--port", "0", "--portfile", pf], start_new_session=True)
    try:
        while not os.path.exists(pf):
            if sp.poll() is not None:
                raise RuntimeError("server died")
            time.sleep(0.1)
        port = int(open(pf).read())
        c = http.client.HTTPConnection("127.0.0.1", port); c.request("GET", "/_paths")
        sizes = json.loads(c.getresponse().read())
        groups = {"small (metadata, <=16KB)": [p for p, s in sizes.items() if s <= 16384],
                  "artifacts (tarballs/zips/wheels, >16KB)": [p for p, s in sizes.items() if s > 16384]}
        out = {}
        for label, cond in (("200", False), ("conditional (304 after first hit)", True)):
            for gname, paths in groups.items():
                if not paths or (cond and "artifacts" in gname):
                    continue
                q = mp.Queue()
                ps = [mp.Process(target=_client, args=(port, paths, secs, q, threads, cond)) for _ in range(procs)]
                [p.start() for p in ps]
                rs = [q.get() for _ in ps]
                [p.join() for p in ps]
                n = sum(r[0] for r in rs); nb = sum(r[1] for r in rs)
                lat = sorted(x for r in rs for x in r[2])
                out[f"{label} / {gname}"] = {"req_per_s": round(n / secs), "MB_per_s": round(nb / secs / 1e6, 1),
                                             "p50_ms": round(lat[len(lat) // 2] * 1000, 3), "p99_ms": round(lat[int(len(lat) * .99)] * 1000, 3),
                                             "clients": procs * threads, "note": "client is Python http.client in 4 processes: a lower bound"}
        return out
    finally:
        try:
            os.killpg(sp.pid, 15); sp.wait(10)
        except Exception:
            os.killpg(sp.pid, 9)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=0)
    ap.add_argument("--portfile")
    ap.add_argument("--latency-ms", type=float, default=0)
    ap.add_argument("--seed", type=int, default=G.SEED)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        print(json.dumps(selftest(), indent=2))
    else:
        serve(a.port, a.portfile, a.latency_ms, a.seed)
