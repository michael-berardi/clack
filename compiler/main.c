/* Clack Stage 0 command line. */
#include "clack.h"
#include "package.h"

static void help(FILE *out) {
    fputs("Clack " CLACK_VERSION " — verified systems programming\n"
          "Usage: clack <command> [path] [options] [-- program arguments ...]\n\n"
          "  new <name>       Create a project with a contract and test\n"
          "  build             Compile a project or a .clack, .cl, .rt or .rs file\n"
          "  eval | -e CODE    Compile and run a snippet (use - to read code from stdin)\n"
          "  run               Build and run the program\n"
          "  test | bench      Build and run the test or benchmark harness\n"
          "  check | verify    Analyze without linking; verify reports proof status\n"
          "  fmt [--check]     Format sources or check their formatting\n"
          "  lsp               Language server for editors, over standard input and output\n"
          "  doctor            Inspect the native toolchain and cache\n"
          "  cache [stats|gc]  Inspect or clear cached artifacts\n"
          "                    gc [--max-size 512M] [--older-than 7d] keeps recent entries\n"
          "  migrate           Import a Rust or Rattle file or Cargo project\n\n"
          "Packages (clack add --help says more):\n"
          "  add <name>...     Use a package; also remove, update, install\n"
          "  tree | outdated   Show what the project uses, and what is newer\n"
          "  search <words>    Look for a package\n"
          "  vendor | publish  Keep copies in the project; put a package in a registry\n\n"
          "Paths default to the current project. Build options:\n"
          "  -o PATH                  Output artifact (native default: .clack-out/<name>)\n"
          "  --release                Enable optimization\n"
          "  --opt-size               Optimize for smaller binaries (-Oz/-Os)\n"
          "  --pgo-train              Build instrumented, train (-- ...), rebuild with PGO\n"
          "  --pgo-use PATH           Rebuild with a merged Clang PGO profile (.profdata)\n"
          "  --diff-opt               run: compare unoptimized vs optimized output and exit\n"
          "  --fix [--dry-run]        check: apply unambiguous fixes (or print diff)\n"
          "  --emit-facts [PATH]      Write optimizer and build facts JSON\n"
          "  --features A,B           Turn on features, for #[cfg(feature = \"A\")]\n"
          "  --target TRIPLE          Select target (see doctor)\n"
          "  --crate-type TYPE        bin, staticlib or cdylib\n"
          "  --strict                 Require static verification\n"
          "  --emit-evidence [PATH]   Write evidence (default .clack-evidence.json)\n"
          "  --emit-antt DIR          Export proof obligations\n"
          "  --emit-header PATH       Emit a C header\n"
          "  --emit-loader PATH       Emit JavaScript (and types) that load a WebAssembly module\n"
          "  --locked | --offline     Keep clack.lock as it is; use no network\n"
          "  --no-cache               Bypass shared cache reads and writes\n"
          "  --strip                  Strip local/debug symbols from output binary\n"
          "  --gpu                    Enable Metal GPU acceleration for std::ml::matmul_f32\n"
          "  --json                   Machine-readable diagnostics or status\n"
          "  --contracts              test: try every function that has requires or ensures\n"
          "  --save | --compare NAME  bench: keep this program; measure in turns with a kept one\n"
          "  --against COMMAND        bench: time the whole program in turns with another\n"
          "  --fail-on-regression     bench: exit with 1 when it is slower\n"
          "  -v, --verbose            Show compiler commands and cache hits\n"
          "  -V, --version            Print version\n"
          "  -h, --help               Print this help\n", out);
}

static void package_help(void) {
    puts("Packages are named under [dependencies] in clack.toml; clack.lock holds the exact versions.\n\n"
         "  clack add args              The newest version\n"
         "  clack add args@1.4          1.4.0 or newer, below 2.0.0\n"
         "  clack add x --path ../x     A folder; --git URL [--rev REV] for a repository\n"
         "  clack remove args\n"
         "  clack update [args]         Newer versions that clack.toml allows\n"
         "  clack install               Fetch what clack.lock says (build, run and test do so too)\n"
         "  clack tree                  What needs what\n"
         "  clack outdated              What has a newer version\n"
         "  clack search json parser    Names and descriptions with these words\n"
         "  clack vendor                Copy every package into vendor/, for builds without a network\n"
         "  clack publish --to FOLDER   Add this package to a registry, which is a folder of plain files\n"
         "    --dry-run                 Only show what would be in it\n"
         "    --withdraw args@1.4.0     Give this version to nobody new\n\n"
         "Options: --locked (fail if clack.lock would change), --offline, --project FOLDER\n"
         "Environment: CLACK_REGISTRY (address or folder), CLACK_REGISTRY_TOKEN");
}

static bool eq(const char *a, const char *b) { return !strcmp(a, b); }

static int usage_error(const char *what, const char *arg) {
    fprintf(stderr, "clack: %s: %s\nTry 'clack --help' for usage.\n", what, arg);
    return 2;
}

int main(int argc, char **argv) {
    if (argc < 2) { help(stderr); return 2; }
    const char *cmd = NULL, *path = NULL;
    BuildRequest req = {0};
    bool fmt_check = false, build_opts = false;
    const char *cache_max_size = NULL, *cache_older_than = NULL;
    /* Direct shebang/script invocation: clack path/to/file.clack [args...] */
    if (argc >= 2 && argv[1][0] != '-') {
        const char *ext = strrchr(argv[1], '.');
        if (ext && (eq(ext, ".clack") || eq(ext, ".cl")) && clack_file_exists(argv[1])) {
            req.input_path = argv[1];
            req.run_argc = argc - 2;
            req.run_argv = argv + 2;
            return clack_cmd_run(&req);
        }
    }
    if (eq(argv[1], "lsp")) return clack_cmd_lsp(argc - 2, argv + 2);
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (eq(a, "--help") || eq(a, "-h")) { help(stdout); return 0; }
        if (eq(a, "--version") || eq(a, "-V")) { puts("clack " CLACK_VERSION); return 0; }
        if (eq(a, "-e")) {
            if (i + 1 >= argc) return usage_error("expected Clack code after", "-e");
            if (path) return usage_error("unexpected argument (use -- before program arguments)", a);
            cmd = "eval";
            path = argv[++i];
            continue;
        }
        if (eq(a, "--")) {
            req.run_argc = argc - i - 1;
            req.run_argv = argv + i + 1;
            break;
        }
        if (*a != '-' || (cmd && eq(cmd, "eval") && eq(a, "-"))) {
            if (!cmd) {
                cmd = a;
                if (clack_is_package_command(cmd)) {
                    for (int k = i + 1; k < argc; ++k) if (eq(argv[k], "--help") || eq(argv[k], "-h")) { package_help(); return 0; }
                    return clack_cmd_package(cmd, argc - i - 1, argv + i + 1);
                }
            }
            else if (!path) path = a;
            else return usage_error("unexpected argument (use -- before program arguments)", a);
            continue;
        }
        if (eq(a, "--json")) { req.json_diag = true; continue; }
        if (eq(a, "--check")) { fmt_check = true; continue; }
        bool build_option = true;
        if (eq(a, "--emit-evidence") && (i + 1 == argc || argv[i + 1][0] == '-'))
            req.evidence_path = ".clack-evidence.json";
        else if (eq(a, "--emit-facts") && (i + 1 == argc || argv[i + 1][0] == '-'))
            req.facts_path = ".clack-facts.json";
        else if (eq(a, "--release")) req.release = true;
        else if (eq(a, "--opt-size")) req.opt_size = true;
        else if (eq(a, "--diff-opt")) req.diff_opt = true;
        else if (eq(a, "--fix")) req.fix = true;
        else if (eq(a, "--dry-run")) req.dry_run = true;
        else if (eq(a, "--pgo-train")) req.pgo_train = true;
        else if (eq(a, "--locked")) req.locked = true;
        else if (eq(a, "--offline")) req.offline = true;
        else if (eq(a, "--strict")) req.verify_strict = true;
        else if (eq(a, "--verify-strict")) return usage_error("unknown option (use --strict)", a);
        else if (eq(a, "--no-cache")) req.no_cache = true;
        else if (eq(a, "--strip")) req.strip_binary = true;
        else if (eq(a, "--gpu")) req.gpu = true;
        else if (eq(a, "--contracts")) req.contracts = true;
        else if (eq(a, "--fail-on-regression")) req.fail_on_regression = true;
        else if (eq(a, "--verbose") || eq(a, "-v")) req.verbose = true;
        else {
            struct { const char *flag; const char **dest; } options[] = {
                {"-o", &req.output_path}, {"--target", &req.target},
                {"--crate-type", &req.crate_type}, {"--emit-evidence", &req.evidence_path},
                {"--emit-antt", &req.antt_out_dir}, {"--emit-header", &req.header_out_path},
                {"--features", &req.features}, {"--save", &req.save}, {"--compare", &req.compare}, {"--against", &req.against},
                {"--emit-loader", &req.loader_out_path},
                {"--emit-facts", &req.facts_path},
                {"--pgo-use", &req.pgo_use},
                {"--max-size", &cache_max_size}, {"--older-than", &cache_older_than}
            };
            size_t j;
            for (j = 0; j < sizeof(options) / sizeof(*options); ++j) {
                size_t n = strlen(options[j].flag);
                if (strncmp(a, options[j].flag, n) || (a[n] && a[n] != '=')) continue;
                const char *value = a[n] ? a + n + 1 : (i + 1 < argc ? argv[++i] : NULL);
                if (!value || !*value || (!a[n] && *value == '-')) return usage_error("expected a value for", a);
                if (options[j].dest == &cache_max_size || options[j].dest == &cache_older_than) build_option = false;
                *options[j].dest = value;
                break;
            }
            if (j == sizeof(options) / sizeof(*options)) return usage_error("unknown option", a);
        }
        if (build_option) build_opts = true;
    }
    if (!cmd) return usage_error("missing command", "clack");
    if (eq(cmd, "help")) { help(stdout); return 0; }
    bool runs = eq(cmd, "run") || eq(cmd, "test") || eq(cmd, "bench") || eq(cmd, "eval");
    bool builds = runs || eq(cmd, "build") || eq(cmd, "check") || eq(cmd, "verify");
    if (req.run_argc && !runs && !(eq(cmd, "build") && req.pgo_train)) return usage_error("program arguments not accepted by", cmd);
    if (req.diff_opt && !eq(cmd, "run")) return usage_error("--diff-opt is only valid for run", cmd);
    if (req.fix && !eq(cmd, "check")) return usage_error("--fix is only valid for check", cmd);
    if (req.dry_run && !req.fix) return usage_error("--dry-run is only valid with --fix", cmd);
    if ((req.pgo_train || req.pgo_use) && !eq(cmd, "build")) return usage_error("--pgo-train and --pgo-use are only valid for build", cmd);
    if (req.pgo_train && req.pgo_use) return usage_error("use either --pgo-train or --pgo-use, not both", cmd);
    if (req.opt_size && !req.release) req.release = true;
    if (req.contracts && !eq(cmd, "test")) return usage_error("--contracts is only valid for test", cmd);
    if ((req.save || req.compare || req.against || req.fail_on_regression) && !eq(cmd, "bench")) return usage_error("--save, --compare, --against and --fail-on-regression are only valid for bench", cmd);
    if (req.fail_on_regression && !req.compare && !req.against) return usage_error("--fail-on-regression needs something to compare with", "--compare NAME or --against COMMAND");
    if (req.against && (req.save || req.compare)) return usage_error("--against compares whole programs, --save and --compare benchmarks", cmd);
    if (fmt_check && !eq(cmd, "fmt")) return usage_error("--check is only valid for fmt", cmd);
    if ((cache_max_size || cache_older_than) && !eq(cmd, "cache"))
        return usage_error("--max-size and --older-than are only valid for cache gc", cmd);
    if (build_opts && !builds) return usage_error("build option not accepted by", cmd);
    if (req.json_diag && !builds && !eq(cmd, "doctor") && !eq(cmd, "cache"))
        return usage_error("--json is not supported by", cmd);
    if (eq(cmd, "new")) return path ? clack_cmd_new(path) : usage_error("expected project name", cmd);
    if (eq(cmd, "doctor")) return path ? usage_error("unexpected argument", path) : clack_cmd_doctor(req.json_diag);
    if (eq(cmd, "cache")) return clack_cmd_cache(path ? path : "stats", cache_max_size, cache_older_than, req.json_diag);
    req.input_path = path ? path : ".";
    if (eq(cmd, "fmt")) return clack_cmd_fmt(req.input_path, fmt_check);
    if (eq(cmd, "migrate")) return clack_cmd_migrate(req.input_path);
    if (eq(cmd, "build")) {
        char output[4096];
        return clack_cmd_build(&req, output, sizeof(output));
    }
    if (eq(cmd, "eval")) return path ? clack_cmd_eval(&req, path) : usage_error("expected Clack code for", "eval");
    if (eq(cmd, "run")) return clack_cmd_run(&req);
    if (eq(cmd, "test")) return clack_cmd_test(&req);
    if (eq(cmd, "bench")) return clack_cmd_bench(&req);
    if (eq(cmd, "check")) return clack_cmd_check(&req);
    if (eq(cmd, "verify")) return clack_cmd_verify(&req);
    return usage_error("unknown command", cmd);
}
