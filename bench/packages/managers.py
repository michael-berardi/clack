"""Package-manager adapters. One class per manager, same interface.

Interface (all paths live under ctx.work/<name>/):
  env()                    isolated environment (HOME, caches, registry URL ...)
  write_project(dir)       manifest + source for the app (no lock file)
  lock_files              files that make up the "lock" (copied from golden/)
  cmd(scenario)            [argv, ...] run in order inside the project, all timed
  clean_cache()            empty the manager's cache (and global store)
  remove_install()         delete the project's install folder (for `warm`)
  installed_count()        number of distinct packages really installed/cached
  locked_count()           number of distinct packages in the lock file
  version()                tool version string
Scenarios: cold cold_locked warm noop add resolve_only (see README.md).
"""
import json, os, re, shutil, subprocess, sys
import graph as G

SCENARIOS = ["cold", "cold_locked", "warm", "noop", "add", "resolve_only"]
HERE = os.path.dirname(os.path.abspath(__file__))


def rm(path):
    if os.path.lexists(path):
        subprocess.run(["chmod", "-R", "u+w", path], check=False, stderr=subprocess.DEVNULL)
        subprocess.run(["rm", "-rf", path], check=True)


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


class Ctx:
    def __init__(self, work, port, graph):
        self.work, self.port, self.graph = work, port, graph
        self.base = f"http://127.0.0.1:{port}"
        tools = os.path.join(HERE, "tools", "node_modules", ".bin")
        self.path = os.pathsep.join([tools, os.environ.get("PATH", "")])


class Manager:
    name = ""
    lock_files = []
    exe = None
    prime_locked = False

    def __init__(self, ctx):
        self.ctx, self.g = ctx, ctx.graph
        self.dir = os.path.join(ctx.work, self.name)
        self.proj = os.path.join(self.dir, "project")
        self.golden = os.path.join(self.dir, "golden")
        self.home = os.path.join(self.dir, "home")
        self.primed = False
        self.state = None
        rm(self.golden)          # lock files embed the registry URL/port: always regenerate per run
        self.expect = G.N_PKGS

    # ---- to override
    def env_extra(self): return {}
    def write_project(self, d): raise NotImplementedError
    def cmd(self, scenario): raise NotImplementedError
    def clean_cache(self): raise NotImplementedError
    def remove_install(self): pass
    def installed_count(self): raise NotImplementedError
    def locked_count(self): raise NotImplementedError
    def version(self): raise NotImplementedError

    # ---- common
    def env(self):
        e = {"PATH": self.ctx.path, "HOME": self.home, "TMPDIR": os.path.join(self.dir, "tmp"), "LANG": "C.UTF-8",
             "TERM": "dumb", "NO_COLOR": "1", "CI": ""}
        e.pop("CI")
        e.update(self.env_extra())
        for d in (self.home, e["TMPDIR"]):
            os.makedirs(d, exist_ok=True)
        return e

    def sh(self, argv, cwd=None, check=True):
        p = subprocess.run(argv, cwd=cwd or self.proj, env=self.env(), capture_output=True, text=True)
        if check and p.returncode:
            raise RuntimeError(f"[{self.name}] {' '.join(argv)} exit {p.returncode}\n--- stdout\n{p.stdout[-1500:]}\n--- stderr\n{p.stderr[-2500:]}")
        return p

    def reset(self, with_lock):
        if with_lock:
            self.ensure_golden()     # may run a cold install in the project dir: do it before we recreate it
        rm(self.proj)
        os.makedirs(self.proj)
        self.write_project(self.proj)
        if with_lock:
            for f in self.lock_files:
                shutil.copy(os.path.join(self.golden, f), os.path.join(self.proj, f))
        self.state = None

    def ensure_golden(self):
        if not all(os.path.exists(os.path.join(self.golden, f)) for f in self.lock_files):
            self.ensure_cache(force=True)

    def ensure_cache(self, force=False):
        """Full cache == the state after one complete `cold` run (metadata + artifacts)."""
        if self.primed and not force:
            return
        self.clean_cache()
        self.reset(False)
        for c in self.cmd("cold"):
            self.sh(c)
        self.check("cold")
        os.makedirs(self.golden, exist_ok=True)
        for f in self.lock_files:
            shutil.copy(os.path.join(self.proj, f), os.path.join(self.golden, f))
        if self.prime_locked:      # go: `mod tidy` leaves .info files of the selected versions uncached; `mod download` completes the cache
            for c in self.cmd("cold_locked"):
                self.sh(c)
        self.primed = True
        self.state = None

    def prep(self, sc):
        keep = self.state == "installed" and sc == "noop" and self.primed
        if sc == "cold":
            self.reset(False); self.clean_cache(); self.primed = False
        elif sc == "cold_locked":
            self.reset(True); self.clean_cache(); self.primed = False   # reset first: may build golden (fills cache)
        elif sc == "warm":
            self.ensure_cache(); self.reset(True); self.remove_install()
        elif sc == "noop":
            self.ensure_cache()
            if not keep:
                self.reset(True)
                for c in self.cmd("cold_locked"):
                    self.sh(c)
                self.state = "installed"
        elif sc == "add":
            self.ensure_cache(); self.reset(True)
            for c in self.cmd("cold_locked"):
                self.sh(c)
        elif sc == "resolve_only":
            self.ensure_cache(); self.reset(False)
        else:
            raise ValueError(sc)

    def after(self, sc):
        if sc == "add":
            self.primed = False     # the added package is now in the cache; rebuild a pristine one next time
        if sc != "noop":
            self.state = None

    def check(self, sc):
        want = self.expect + (1 if sc == "add" else 0)
        probs = []
        if sc in ("cold", "resolve_only", "add"):
            n = self.locked_count()
            if n != want: probs.append(f"lock has {n} packages, expected {want}")
        if sc != "resolve_only":
            n = self.installed_count()
            if n != want: probs.append(f"{n} packages installed/cached, expected {want}")
        if probs:
            raise RuntimeError(f"[{self.name}/{sc}] verification failed: " + "; ".join(probs))

    def _ver(self, argv):
        p = subprocess.run(argv, env=self.env(), capture_output=True, text=True, cwd=self.dir if os.path.isdir(self.dir) else None)
        return (p.stdout + p.stderr).strip().splitlines()[0] if (p.stdout + p.stderr).strip() else "?"

    def deps_direct(self):
        return self.g["app"]["deps"]


def count_re(path, pattern):
    with open(path) as f:
        return len(set(re.findall(pattern, f.read(), re.M)))


def count_dirs(path, prefix="pkg"):
    return len([d for d in os.listdir(path) if d.startswith(prefix)]) if os.path.isdir(path) else 0


# ======================================================================= npm
class Npm(Manager):
    name = "npm"
    lock_files = ["package-lock.json"]
    pm_cmd = "npm"

    def env_extra(self):
        d = self.dir
        return {"npm_config_registry": self.ctx.base + "/npm/", "npm_config_cache": os.path.join(d, "cache"),
                "npm_config_userconfig": os.path.join(d, "userrc"), "npm_config_globalconfig": os.path.join(d, "globalrc"),
                "npm_config_prefix": os.path.join(d, "prefix")}

    def write_project(self, d):
        a = self.g["app"]
        put(os.path.join(d, "package.json"), json.dumps({"name": a["name"], "version": "0.1.0", "private": True,
                                                         "dependencies": {n: f"^{m}" for n, m in a["deps"]}}, indent=2) + "\n")

    def cmd(self, sc):
        return {"cold": [["npm", "install"]], "cold_locked": [["npm", "ci"]], "warm": [["npm", "ci"]],
                "noop": [["npm", "install"]], "add": [["npm", "install", "pkgadd@^1.4.0"]],
                "resolve_only": [["npm", "install", "--package-lock-only"]]}[sc]

    def clean_cache(self):
        rm(os.path.join(self.dir, "cache"))

    def remove_install(self):
        rm(os.path.join(self.proj, "node_modules"))

    def installed_count(self):
        n = os.path.join(self.proj, "node_modules")
        c = count_dirs(n)
        if c:   # also verify 12 sources + package.json per package
            files = sum(len(os.listdir(os.path.join(n, d))) for d in os.listdir(n) if d.startswith("pkg"))
            if files != c * (G.FILES + 1):
                raise RuntimeError(f"[{self.name}] {files} top-level files in {c} packages, expected {c * (G.FILES + 1)}")
        return c

    def locked_count(self):
        with open(os.path.join(self.proj, "package-lock.json")) as f:
            pk = json.load(f)["packages"]
        return len([k for k in pk if re.fullmatch(r"node_modules/pkg\w+", k)])

    def version(self):
        return self._ver(["npm", "--version"])


# ======================================================================= pnpm
class Pnpm(Npm):
    name = "pnpm"
    lock_files = ["pnpm-lock.yaml"]

    def env_extra(self):
        d = self.dir
        e = {"npm_config_registry": self.ctx.base + "/npm/", "PNPM_HOME": os.path.join(d, "pnpm-home"),
                "npm_config_store_dir": os.path.join(d, "store"), "npm_config_cache_dir": os.path.join(d, "cache"),
                "npm_config_state_dir": os.path.join(d, "state"), "npm_config_update_notifier": "false",
                "XDG_CACHE_HOME": os.path.join(d, "xdg-cache"), "XDG_DATA_HOME": os.path.join(d, "xdg-data"),
                "XDG_STATE_HOME": os.path.join(d, "xdg-state"), "XDG_CONFIG_HOME": os.path.join(d, "xdg-config")}
        for k in ("registry", "store_dir", "cache_dir", "state_dir", "update_notifier"):    # pnpm >= 11 reads pnpm_config_*
            e["pnpm_config_" + k] = e["npm_config_" + k]
        return e

    def cmd(self, sc):
        return {"cold": [["pnpm", "install"]], "cold_locked": [["pnpm", "install", "--frozen-lockfile"]],
                "warm": [["pnpm", "install", "--frozen-lockfile"]], "noop": [["pnpm", "install", "--frozen-lockfile"]],
                "add": [["pnpm", "add", "pkgadd@^1.4.0"]], "resolve_only": [["pnpm", "install", "--lockfile-only"]]}[sc]

    def clean_cache(self):
        for x in ("cache", "store", "state", "xdg-cache", "xdg-data", "xdg-state", "pnpm-home"):
            rm(os.path.join(self.dir, x))

    def installed_count(self):
        d = os.path.join(self.proj, "node_modules", ".pnpm")
        return len([x for x in os.listdir(d) if re.match(r"pkg\w+@", x)]) if os.path.isdir(d) else 0

    def locked_count(self):
        return count_re(os.path.join(self.proj, "pnpm-lock.yaml"), r"^  '?(pkg\w+@[\d.]+)'?:")

    def version(self):
        return self._ver(["pnpm", "--version"])


# ======================================================================= bun
class Bun(Npm):
    name = "bun"
    lock_files = ["bun.lock"]

    def env_extra(self):
        d = self.dir
        return {"BUN_INSTALL": os.path.join(d, "bun-home"), "BUN_INSTALL_CACHE_DIR": os.path.join(d, "cache"),
                "BUN_RUNTIME_TRANSPILER_CACHE_PATH": "0", "XDG_CACHE_HOME": os.path.join(d, "xdg-cache"),
                "XDG_CONFIG_HOME": os.path.join(d, "xdg-config"), "XDG_DATA_HOME": os.path.join(d, "xdg-data"),
                "DO_NOT_TRACK": "1", "BUN_FEATURE_FLAG_DISABLE_UPGRADE_CHECK": "1"}

    def write_project(self, d):
        super().write_project(d)
        put(os.path.join(d, "bunfig.toml"), f'[install]\nregistry = "{self.ctx.base}/npm/"\n')

    def cmd(self, sc):
        return {"cold": [["bun", "install"]], "cold_locked": [["bun", "install", "--frozen-lockfile"]],
                "warm": [["bun", "install", "--frozen-lockfile"]], "noop": [["bun", "install", "--frozen-lockfile"]],
                "add": [["bun", "add", "pkgadd@^1.4.0"]], "resolve_only": [["bun", "install", "--lockfile-only"]]}[sc]

    def clean_cache(self):
        for x in ("cache", "bun-home", "xdg-cache", "xdg-data"):
            rm(os.path.join(self.dir, x))

    def installed_count(self):
        return count_dirs(os.path.join(self.proj, "node_modules"))

    def locked_count(self):
        return count_re(os.path.join(self.proj, "bun.lock"), r'\["(pkg\w+)@')

    def version(self):
        return self._ver(["bun", "--version"])


# ======================================================================= uv
class Uv(Manager):
    name = "uv"
    lock_files = ["uv.lock"]

    def env_extra(self):
        d = self.dir
        return {"UV_CACHE_DIR": os.path.join(d, "cache"), "UV_NO_CONFIG": "1", "UV_DEFAULT_INDEX": self.ctx.base + "/pypi/simple/",
                "UV_PYTHON_DOWNLOADS": "never", "UV_PYTHON_PREFERENCE": "only-system", "UV_NO_PROGRESS": "1",
                "UV_PYTHON_INSTALL_DIR": os.path.join(d, "pythons"), "UV_TOOL_DIR": os.path.join(d, "tools"),
                "XDG_CACHE_HOME": os.path.join(d, "xdg-cache"), "XDG_DATA_HOME": os.path.join(d, "xdg-data"),
                "XDG_CONFIG_HOME": os.path.join(d, "xdg-config"), "UV_NO_ENV_FILE": "1"}

    def write_project(self, d):
        a = self.g["app"]
        deps = ", ".join(f'"{n}>={m},<2"' for n, m in a["deps"])
        put(os.path.join(d, "pyproject.toml"), f'[project]\nname = "app"\nversion = "0.1.0"\nrequires-python = ">=3.9"\ndependencies = [{deps}]\n\n[tool.uv]\npackage = false\n')

    def cmd(self, sc):
        return {"cold": [["uv", "sync"]], "cold_locked": [["uv", "sync", "--locked"]], "warm": [["uv", "sync", "--locked"]],
                "noop": [["uv", "sync", "--locked"]], "add": [["uv", "add", "pkgadd>=1.4.0,<2"]],
                "resolve_only": [["uv", "lock"]]}[sc]

    def clean_cache(self):
        for x in ("cache", "xdg-cache", "xdg-data", "pythons", "tools"):
            rm(os.path.join(self.dir, x))

    def remove_install(self):
        rm(os.path.join(self.proj, ".venv"))

    def installed_count(self):
        import glob
        return len(glob.glob(os.path.join(self.proj, ".venv", "lib", "python*", "site-packages", "pkg*.dist-info")))

    def locked_count(self):
        return count_re(os.path.join(self.proj, "uv.lock"), r'^name = "(pkg\w+)"')

    def version(self):
        return self._ver(["uv", "--version"])


# ======================================================================= cargo
class Cargo(Manager):
    name = "cargo"
    lock_files = ["Cargo.lock"]

    def __init__(self, ctx):
        super().__init__(ctx)
        self.cargo_home = os.path.join(self.dir, "cargo-home")
        p = subprocess.run(["rustup", "which", "cargo"], capture_output=True, text=True)
        self.exe = p.stdout.strip() if p.returncode == 0 and p.stdout.strip() else "cargo"

    def env_extra(self):
        e = {"CARGO_HOME": self.cargo_home, "CARGO_TERM_COLOR": "never", "CARGO_TERM_PROGRESS_WHEN": "never"}
        ru = os.path.expanduser("~/.rustup")      # toolchains only (read-only use)
        if os.path.isdir(ru):
            e["RUSTUP_HOME"] = ru
        e["PATH"] = self.ctx.path + os.pathsep + os.path.expanduser("~/.cargo/bin")
        return e

    def env(self):
        os.makedirs(self.cargo_home, exist_ok=True)
        cfg = os.path.join(self.cargo_home, "config.toml")
        want = (f'[source.crates-io]\nreplace-with = "pkgbench"\n\n[registries.pkgbench]\nindex = "sparse+{self.ctx.base}/cargo/index/"\n')
        if not os.path.exists(cfg) or open(cfg).read() != want:
            put(cfg, want)
        return super().env()

    def write_project(self, d):
        a = self.g["app"]
        toml = '[package]\nname = "app"\nversion = "0.1.0"\nedition = "2021"\n\n[dependencies]\n' + "".join(f'{n} = "{m}"\n' for n, m in a["deps"])
        put(os.path.join(d, "Cargo.toml"), toml)
        put(os.path.join(d, "src", "main.rs"), "fn main() {}\n")

    def cmd(self, sc):
        c = self.exe
        return {"cold": [[c, "fetch"]], "cold_locked": [[c, "fetch", "--locked"]], "warm": [[c, "fetch", "--locked"]],
                "noop": [[c, "fetch", "--locked"]], "add": [[c, "add", "pkgadd@1.4.0"], [c, "fetch"]],
                "resolve_only": [[c, "generate-lockfile"]]}[sc]

    def clean_cache(self):
        for x in ("registry", "git"):
            rm(os.path.join(self.cargo_home, x))

    def installed_count(self):
        import glob
        return len(glob.glob(os.path.join(self.cargo_home, "registry", "cache", "*", "*.crate")))

    def locked_count(self):
        return count_re(os.path.join(self.proj, "Cargo.lock"), r'^name = "(pkg\w+)"')

    def version(self):
        return self._ver([self.exe, "--version"])


# ======================================================================= go
class Go(Manager):
    name = "go"
    prime_locked = True
    lock_files = ["go.mod", "go.sum"]

    def env_extra(self):
        d = self.dir
        pre = self.g["go_prefix"]
        return {"GOPATH": os.path.join(d, "gopath"), "GOMODCACHE": os.path.join(d, "modcache"), "GOCACHE": os.path.join(d, "gobuild"),
                "GOENV": "off", "GOPROXY": self.ctx.base + "/go", "GONOSUMDB": pre, "GOTOOLCHAIN": "local", "GOWORK": "off",
                "GOFLAGS": "", "GOTELEMETRY": "off", "GOTELEMETRYDIR": os.path.join(d, "gotelemetry")}

    def write_project(self, d):
        pre = self.g["go_prefix"]
        put(os.path.join(d, "go.mod"), "module app\n\ngo 1.21\n")
        imports = "".join(f'\t_ "{pre}/{n}"\n' for n, _ in self.g["app"]["deps"])
        put(os.path.join(d, "main.go"), f"package main\n\nimport (\n{imports})\n\nfunc main() {{}}\n")

    def cmd(self, sc):
        pre = self.g["go_prefix"]
        return {"cold": [["go", "mod", "tidy"]], "cold_locked": [["go", "mod", "download"]], "warm": [["go", "mod", "download"]],
                "noop": [["go", "mod", "download"]], "add": [["go", "get", f"{pre}/pkgadd@v1.4.0"]],
                "resolve_only": [["go", "mod", "tidy"]]}[sc]

    def clean_cache(self):
        for x in ("modcache", "gopath", "gobuild"):
            rm(os.path.join(self.dir, x))

    def remove_install(self):      # extracted module trees only; the download cache (zips) stays
        rm(os.path.join(self.dir, "modcache", self.g["go_prefix"]))

    def _dirs(self):
        d = os.path.join(self.dir, "modcache", self.g["go_prefix"])
        return [x for x in os.listdir(d) if re.fullmatch(r"pkg\w+@v1\.4\.0", x)] if os.path.isdir(d) else []

    def installed_count(self):
        ds = self._dirs()
        base = os.path.join(self.dir, "modcache", self.g["go_prefix"])
        for x in ds[:5]:
            n = len(os.listdir(os.path.join(base, x)))
            if n != G.FILES + 1:
                raise RuntimeError(f"[go] {x} has {n} files, expected {G.FILES + 1}")
        return len(ds)

    def locked_count(self):
        return count_re(os.path.join(self.proj, "go.mod"), r"^\s*(?:require\s+)?" + re.escape(self.g["go_prefix"]) + r"/(pkg\w+) v")

    def version(self):
        return self._ver(["go", "version"])


# ======================================================================= clack
class ClackManager(Manager):
    """A package is one checked file in the store and is never unpacked, so there is no install folder: as for cargo, "installed"
    is what the store holds. CLACK names the binary to test (default: the one on PATH)."""
    name = "clack"
    lock_files = ["clack.lock"]

    def __init__(self, ctx):
        super().__init__(ctx)
        self.exe = os.environ.get("CLACK") or "clack"

    def env_extra(self):
        return {"CLACK_CACHE_DIR": os.path.join(self.dir, "cache"), "CLACK_REGISTRY": self.ctx.base + "/clack"}

    def write_project(self, d):
        a = self.g["app"]
        put(os.path.join(d, "clack.toml"), '[package]\nname = "app"\nversion = "0.1.0"\n\n[dependencies]\n' + "".join(f'{n} = "{m}"\n' for n, m in a["deps"]))
        put(os.path.join(d, "src", "main.clack"), "fn main() {}\n")

    def cmd(self, sc):
        c = self.exe
        return {"cold": [[c, "install"]], "cold_locked": [[c, "install", "--locked"]], "warm": [[c, "install", "--locked"]], "noop": [[c, "install", "--locked"]],
                "add": [[c, "add", "pkgadd@1.4.0"]], "resolve_only": [[c, "update"]]}[sc]

    def clean_cache(self):
        rm(os.path.join(self.dir, "cache"))

    def installed_count(self):
        d = os.path.join(self.dir, "cache", "packages")
        return sum(len(n) == 64 for n in os.listdir(d)) if os.path.isdir(d) else 0

    def locked_count(self):
        return count_re(os.path.join(self.proj, "clack.lock"), r"^(pkg\w+) ")

    def version(self):
        return self._ver([self.exe, "--version"])


MANAGERS = {c.name: c for c in (Cargo, Go, Npm, Pnpm, Uv, Bun, ClackManager)}
DEFAULT = ["clack", "cargo", "go", "npm", "pnpm", "uv", "bun"]
