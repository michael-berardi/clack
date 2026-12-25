# Wine for the Windows tests, on a machine that has none (or none that runs: CrossOver on a Mac without Rosetta).
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends wine64 wine ca-certificates python3 openssl && rm -rf /var/lib/apt/lists/*
# Without a UTF-8 locale wine knows no file name with an ü in it.
ENV WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" HOME=/root LANG=C.UTF-8 XDG_RUNTIME_DIR=/run/wine
RUN mkdir -m 700 /run/wine
RUN wineboot -i && wineserver -w
CMD ["sleep", "infinity"]
