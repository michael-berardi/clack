<!-- update-contract: v1 -->
# Updating Clack

Check the latest Clack release from the public GitHub Releases page (`michael-berardi/clack`) or via Homebrew / local rebuild:

- **Verify checksums:** Every release ships `SHA256SUMS` (and `clack-SHA256SUMS`) covering the platform release archive.
- **Going back:** `make install` replaces the previous compiler. To return to an older version, check out its tag and run `make install` again.
- **Zero telemetry:** Clack performs no background phone-home calls during compilation or verification.
