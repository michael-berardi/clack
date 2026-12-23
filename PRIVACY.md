# Privacy

Clack runs on your computer. It has no telemetry, no account and no identifier, and it never sends your source code anywhere.

## When it uses the network

Only for packages, and only when a project uses some or you ask for one:

- `clack add`, `update`, `outdated`, `search` and `install`, and `clack publish` with a registry at an address, ask the registry for its list and for packages.
- `clack build`, `run`, `test`, `check` and `verify` download a package of your project that is not on your computer yet. Without packages they make no requests.
- Packages from a Git address are fetched with your own `git`.

The registry is this repository on GitHub, or the one you set in `CLACK_REGISTRY`. It sees your IP address, which files are asked for, and that Clack asks. It gets `CLACK_REGISTRY_TOKEN` if you set one; no other address does.

`--offline` forbids all of this. `clack vendor` copies the packages into your project, and then nothing is downloaded.

## What is kept

Build results and packages are in one folder, `~/.cache/clack`. `clack cache stats` shows it, and `clack cache gc` empties it.
