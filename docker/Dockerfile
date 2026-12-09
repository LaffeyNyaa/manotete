# syntax=docker/dockerfile:1

FROM ubuntu:24.04 AS builder

ARG VCPKG_COMMIT=5cad485d1ddb649c8fa1022bf0b3908555e6e6ba

ENV DEBIAN_FRONTEND=noninteractive

# GitHub-hosted runners cannot reliably reach Canonical's public archive
# hosts; apt runs against the Azure mirror first and falls back to the default
# mirror on the last attempt, retrying the whole download three times.
RUN sources=/etc/apt/sources.list.d/ubuntu.sources; \
    sed -i -E 's#https?://(archive|security)\.ubuntu\.com/ubuntu/?#http://azure.archive.ubuntu.com/ubuntu/#g' "$sources"; \
    for attempt in 1 2 3; do \
        apt-get update \
        && apt-get install -y --no-install-recommends \
            build-essential \
            clang \
            lld \
            llvm \
            cmake \
            ninja-build \
            ca-certificates \
            git \
            curl \
            zip \
            unzip \
            tar \
            file \
            pkg-config \
            autoconf \
            autoconf-archive \
            automake \
            libtool \
            libltdl-dev \
            bison \
            flex \
            patchelf \
            python3 \
            python3-venv \
            perl \
            libx11-dev \
            libxext-dev \
            libxrandr-dev \
            libxcursor-dev \
            libxfixes-dev \
            libxi-dev \
            libxss-dev \
            libxtst-dev \
            libxkbcommon-dev \
            libwayland-dev \
            libwayland-bin \
            wayland-protocols \
            libegl1-mesa-dev \
            libgl1-mesa-dev \
            libgles2-mesa-dev \
            libibus-1.0-dev \
            libdbus-1-dev \
        && break; \
        [ "$attempt" = 3 ] && exit 1; \
        sleep 15; \
        rm -rf /var/lib/apt/lists/*; \
        if [ "$attempt" = 2 ]; then \
            sed -i 's|azure\.archive\.ubuntu\.com|archive.ubuntu.com|g' "$sources"; \
        fi; \
    done \
    && rm -rf /var/lib/apt/lists/*

# The bootstrap download has failed with a nonstandard HTTP 618; retry it,
# then build vcpkg-tool from its pinned source archive as a last resort.
RUN git clone --filter=blob:none https://github.com/microsoft/vcpkg /opt/vcpkg \
    && git -C /opt/vcpkg checkout "$VCPKG_COMMIT" \
    && ( for attempt in 1 2 3; do \
             /opt/vcpkg/bootstrap-vcpkg.sh -disableMetrics && break; \
             [ "$attempt" = 3 ] && exit 1; \
             sleep 15; \
         done ) \
    || ( . /opt/vcpkg/scripts/vcpkg-tool-metadata.txt \
         && curl -fsSL --retry 10 --retry-all-errors --retry-delay 5 \
                 -o /tmp/vcpkg-tool.zip \
                 "https://github.com/microsoft/vcpkg-tool/archive/$VCPKG_TOOL_RELEASE_TAG.zip" \
         && echo "$VCPKG_TOOL_SOURCE_SHA  /tmp/vcpkg-tool.zip" | sha512sum -c - \
         && unzip -q /tmp/vcpkg-tool.zip -d /tmp/vcpkg-tool \
         && cmake -S "/tmp/vcpkg-tool/vcpkg-tool-$VCPKG_TOOL_RELEASE_TAG" \
                  -B /tmp/vcpkg-tool/build -G Ninja \
                  -DCMAKE_BUILD_TYPE=Release -DVCPKG_DEVELOPMENT_WARNINGS=OFF \
         && cmake --build /tmp/vcpkg-tool/build \
         && cp /tmp/vcpkg-tool/build/vcpkg /opt/vcpkg/vcpkg )

ENV VCPKG_ROOT=/opt/vcpkg

COPY . /src

WORKDIR /src

RUN --mount=type=cache,target=/src/build \
    --mount=type=cache,target=/opt/vcpkg/downloads \
    --mount=type=cache,target=/root/.cache/vcpkg/archives \
    python3 scripts/build.py --clang --release --no-tests \
    && cp -a build/clang-release/dist /opt/dist

FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive \
    XDG_DATA_HOME=/data \
    HOME=/home/manotete

LABEL org.opencontainers.image.title="manotete" \
      org.opencontainers.image.description="Headless Manotete room server" \
      org.opencontainers.image.source="https://github.com/LaffeyNyaa/manotete" \
      org.opencontainers.image.licenses="AGPL-3.0-or-later"

RUN sources=/etc/apt/sources.list.d/ubuntu.sources; \
    sed -i -E 's#https?://(archive|security)\.ubuntu\.com/ubuntu/?#http://azure.archive.ubuntu.com/ubuntu/#g' "$sources"; \
    for attempt in 1 2 3; do \
        apt-get update \
        && apt-get install -y --no-install-recommends ca-certificates jq unzip \
        && break; \
        [ "$attempt" = 3 ] && exit 1; \
        sleep 15; \
        rm -rf /var/lib/apt/lists/*; \
        if [ "$attempt" = 2 ]; then \
            sed -i 's|azure\.archive\.ubuntu\.com|archive.ubuntu.com|g' "$sources"; \
        fi; \
    done \
    && rm -rf /var/lib/apt/lists/* \
    && mkdir -p /home/manotete /data \
    && chown 1000:1000 /home/manotete /data

COPY --from=builder /opt/dist /opt/manotete

COPY docker/entrypoint.sh /usr/local/bin/manotete-entrypoint

RUN chmod 0755 /usr/local/bin/manotete-entrypoint

USER 1000:1000

WORKDIR /home/manotete

ENTRYPOINT ["/usr/local/bin/manotete-entrypoint"]
