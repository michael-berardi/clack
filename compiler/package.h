/* Clack Stage 0: packages. See docs/packages.md for the registry and the file formats. */
#ifndef CLACK_PACKAGE_H
#define CLACK_PACKAGE_H
#include "clack.h"

/* The library of one dependency, as the compiler sees it. The first of a set is the project itself. */
typedef struct PackageName { const char *alias; int to; } PackageName;  /* `alias::` there is the package `to` */
typedef struct Package {
    const char *name, *version;   /* version: NULL for a folder */
    const char *mount;            /* the module all of it is in; NULL for the project */
    const char *entry, *dir;      /* its library source and the folder of its modules */
    const char *root;             /* where its files are on this disk, once package_files() was asked; NULL before */
    const char *manifest;
    const char *says_version, *features;  /* `version` and `default` of `[features]` in it, "a,b"; NULL if it does not say */
    const char *bundle; size_t bundle_len;  /* NULL for a folder */
    PackageName *uses; int use_count;
} Package;
typedef struct PackageSet { Package *v; int n; } PackageSet;

/* Which network and lock behaviour a command asked for. */
typedef struct PackageOptions { bool offline, locked, quiet; } PackageOptions;

/* Everything the project at `root` depends on, downloaded and checked if need be. The sources join `ss`. */
bool clack_packages_load(Arena *a, const char *root, const char *manifest, const PackageOptions *opt, SourceSet *ss, PackageSet *out);
/* The files of a package in a folder of their own, for the C compiler. */
bool clack_package_files(Arena *a, Package *p);
/* A path that stays inside a package; and one that this package has. */
bool clack_package_path(const char *path);
bool clack_package_has(Arena *a, const Package *p, const char *path);
/* add, remove, update, install, publish, tree, outdated, search, vendor */
bool clack_is_package_command(const char *cmd);
int clack_cmd_package(const char *cmd, int argc, char **argv);

/* The manifest reader, shared with the driver. */
const char *clack_toml_space(const char *s, bool lines);
const char *clack_toml_string(Arena *a, const char **cursor);
bool clack_std_module(const char *name);

/* ---- fetch.c ---- */
typedef struct Fetch {
    char *url;
    char *etag;             /* sent if set; the answer's on return */
    StrBuf body;
    long status;            /* HTTP status; 0 if there was no answer */
    char error[128];
    int kind, index, tries;
    void *handle, *headers;
} Fetch;
typedef struct Net Net;
typedef void (*FetchDone)(Net *, Fetch *, void *);
Net *clack_net_open(const char *token, char *why, size_t why_cap);
void clack_net_get(Net *, const char *url, const char *etag, int kind, int index);
/* Runs until nothing is left to fetch; `done` may ask for more. */
void clack_net_run(Net *, FetchDone done, void *ctx);
int clack_net_requests(const Net *);
void clack_net_close(Net *);

#endif
