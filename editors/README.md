# Clack in your editor

`clack lsp` is a language server: the editor starts it and talks to it over standard input and output. It needs nothing but Clack itself, and `clack` has to be in your `PATH`. It works on Rust files (`.rs`) of a project with a `clack.toml` too.

You get errors, borrow checks and unproved promises as you type, for the whole project and before you save; hover with the inferred type, the contract, and whether each promise is proved; completion in half-typed code; definition, type, implementations, references, rename; the types a `let` leaves out; quick fixes; formatting; folding; symbols; colors by meaning.

**VS Code** (and editors built on it): the extension is in `vscode/`. It uses Microsoft's language client.

```sh
cd editors/vscode && npm install && npx @vscode/vsce package --allow-missing-repository && code --install-extension clack-0.1.0.vsix
```

If `clack` is not in the `PATH` of VS Code, set `clack.path`.

**Neovim** 0.11 or newer: copy `neovim/clack.lua` to `~/.config/nvim/plugin/`.

**Helix**: add `helix/languages.toml` to `~/.config/helix/languages.toml`, and copy `helix/queries/clack` to `~/.config/helix/runtime/queries/clack`. It colors with the Rust grammar that Helix has.

**Zed**: copy `zed/settings.json` to `.zed/settings.json` in the project. Zed has no way to add a language in its settings, so this makes it treat Clack files as Rust and start `clack lsp` in the place of rust-analyzer, in this project only.

**Others**: start `clack lsp` for `.clack`, `.cl` and `.rt` files, with the folder of `clack.toml` as the root.
