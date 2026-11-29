# opend2k-server in a container (docs/online-play.md; server/deploy/README.md "Docker").
# Build from the repository root with the server/ folder as the context:
#   docker build -f server/deploy/Dockerfile -t opend2k-server server
#   docker run -d --name opend2k-server --restart unless-stopped -p 47200:47200/udp opend2k-server
# Stats persistence: add -v opend2k-stats:/data and --set stats_file=/data/stats.json (a volume the nobody user can write).
# Settings: mount a file over /etc/opend2k-server.conf (-v ./opend2k-server.conf:/etc/opend2k-server.conf:ro).

FROM debian:bookworm-slim AS build
RUN apt-get update \
 && apt-get install -y --no-install-recommends g++ cmake ninja-build \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY common ./common
COPY src ./src
COPY tests ./tests
RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build \
 && ./build/server_test \
 && strip build/opend2k-server

FROM debian:bookworm-slim
COPY --from=build --chmod=0755 /src/build/opend2k-server /usr/local/bin/opend2k-server
COPY --chmod=0644 deploy/opend2k-server.conf /etc/opend2k-server.conf
USER nobody
EXPOSE 47200/udp
HEALTHCHECK --interval=30s --timeout=5s --retries=3 CMD ["/usr/local/bin/opend2k-server", "--query", "127.0.0.1:47200"]
ENTRYPOINT ["/usr/local/bin/opend2k-server", "--config", "/etc/opend2k-server.conf"]
