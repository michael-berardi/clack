# Wine for the Windows tests, on a machine that has none (or none that runs: CrossOver on a Mac without Rosetta).
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends wine64 wine ca-certificates python3 && rm -rf /var/lib/apt/lists/*
ENV WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" HOME=/root
RUN wineboot -i && wineserver -w
CMD ["sleep", "infinity"]
