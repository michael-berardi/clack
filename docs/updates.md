<!-- update-contract: v1 -->
# Updating Clack

Check the latest Clack release from the public GitHub Releases page (`michael-berardi/clack`) or via Homebrew / local rebuild:

- **Verify checksums:** Every release ships `SHA256SUMS` (and `clack-SHA256SUMS`) covering the platform release archive.
- **Rollback safety:** Installing a new binary preserves the prior compiler at `~/.local/bin/clack.previous` so you can roll back cleanly if needed.
- **Zero telemetry:** Clack performs no background phone-home calls during compilation or verification.
