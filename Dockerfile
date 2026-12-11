# syntax=docker/dockerfile:1.6
FROM ubuntu:24.04 AS build
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential cmake git libsqlite3-dev ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY . .
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOPTPRICER_BUILD_TESTS=OFF \
 && cmake --build build -j"$(nproc)"

FROM ubuntu:24.04 AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends \
        libsqlite3-0 ca-certificates \
    && rm -rf /var/lib/apt/lists/*
COPY --from=build /src/build/optpricer /usr/local/bin/optpricer
ENTRYPOINT ["/usr/local/bin/optpricer"]
CMD ["--help"]
