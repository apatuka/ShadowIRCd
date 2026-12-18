FROM debian:bookworm-slim AS linux
RUN apt-get update && apt-get install -y --no-install-recommends \
    cmake ninja-build gcc libc6-dev libcrypt-dev gcc-mingw-w64-x86-64-posix \
    python3 make perl ca-certificates curl libpcre2-dev libsodium-dev libssl-dev \
    openssl && rm -rf /var/lib/apt/lists/*
WORKDIR /src
FROM linux AS both
COPY cmake/build-mingw-deps.sh /tmp/build-mingw-deps.sh
RUN --mount=type=bind,source=cmake/deps,target=/tmp/deps sh /tmp/build-mingw-deps.sh
