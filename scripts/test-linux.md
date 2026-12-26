# test-linux.sh

Builds the committed tree (`HEAD`) and runs `tests/trust` on Debian with gcc, Debian with clang, and Alpine (musl).

```sh
scripts/test-linux.sh                      # all three
scripts/test-linux.sh musl                 # one of them
TESTS="tests/trust/test_json.sh" scripts/test-linux.sh gcc
```

It uses [Linack](https://github.com/michael-berardi/linack) if it is installed, else Docker.

- The packages are installed in an image, `clack-test-linux-<kind>-<arch>`, which is built once and reused. The gcc image includes clang and serves both. The first
  build downloads a few hundred MB and can take many minutes on a slow line. Remove the image (`rmi`) to get newer
  packages.
- Each run is a new container, which ends with the command. It shares no folder with the host: the sources go in
  through stdin.

| Variable | Meaning | Default |
| --- | --- | --- |
| `TESTS` | test scripts, as paths in the repository | `tests/trust/test_*.sh` |
| `CLACK_LINUX_RUNTIME` | `linack` or `docker` | what is installed |
| `CLACK_LINUX_PLATFORM` | `linux/arm64` or `linux/amd64` | the host's |
| `CLACK_LINUX_CPUS` | CPUs of the test container | 6 |
| `CLACK_LINUX_MEMORY` | memory of the test container | 8g |

A warm Linack microVM is not used, because a run that names CPUs and memory gets one of its own.
