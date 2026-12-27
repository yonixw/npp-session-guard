FROM debian:bookworm-slim AS tools
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++-mingw-w64-i686-win32 g++-mingw-w64-x86-64-win32 make && rm -rf /var/lib/apt/lists/*

FROM tools AS build
WORKDIR /w
COPY Makefile ./
COPY src ./src
RUN make -j2

FROM scratch
COPY --from=build /w/dist/ /
