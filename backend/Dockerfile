FROM debian:trixie-slim AS build
ENV DEBIAN_FRONTEND=noninteractive

RUN --mount=type=cache,target=/var/cache/apt,sharing=locked \
    --mount=type=cache,target=/var/lib/apt,sharing=locked \
    apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake git pkg-config curl ca-certificates \
      protobuf-compiler protobuf-compiler-grpc libprotobuf-dev \
      libgrpc-dev libgrpc++-dev libc-ares-dev libabsl-dev libre2-dev \
      libpq-dev libpqxx-dev libssl-dev libcurl4-openssl-dev zlib1g-dev \
      pax-utils \
    && rm -rf /var/lib/apt/lists/*

# Build hiredis from source to provide CMake config files for redis++
RUN git clone --depth 1 https://github.com/redis/hiredis.git /tmp/hiredis \
 && cmake -S /tmp/hiredis -B /tmp/hiredis/build \
      -DCMAKE_INSTALL_PREFIX=/usr/local \
      -DCMAKE_BUILD_TYPE=Release \
 && cmake --build /tmp/hiredis/build -j"$(nproc)" \
 && cmake --install /tmp/hiredis/build \
 && rm -rf /tmp/hiredis

# Build redis-plus-plus from source (Debian bookworm lacks libredis++ package)
RUN git clone --depth 1 https://github.com/sewenew/redis-plus-plus.git /tmp/redis-plus-plus \
 && cmake -S /tmp/redis-plus-plus -B /tmp/redis-plus-plus/build \
      -DREDIS_PLUS_PLUS_BUILD_TEST=OFF \
      -DCMAKE_INSTALL_PREFIX=/usr/local \
      -DCMAKE_BUILD_TYPE=Release \
 && cmake --build /tmp/redis-plus-plus/build -j"$(nproc)" \
 && cmake --install /tmp/redis-plus-plus/build \
 && rm -rf /tmp/redis-plus-plus

WORKDIR /deps
RUN git clone --branch 1.11.329 https://github.com/aws/aws-sdk-cpp.git \
 && cd aws-sdk-cpp && git submodule update --init --recursive

RUN cmake -S aws-sdk-cpp -B aws-sdk-cpp/build \
      -DLEGACY_BUILD=ON \
      -DBUILD_ONLY="s3;core" \
      -DENABLE_TESTING=OFF \
      -DBUILD_SHARED_LIBS=ON \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_INSTALL_PREFIX=/usr/local \
 && cmake --build aws-sdk-cpp/build -j"$(nproc)" \
 && cmake --install aws-sdk-cpp/build

WORKDIR /src
COPY . /src

RUN rm -rf build \
 && cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
 && cmake --build build -j"$(nproc)" \
 && if [[ -f build/src/wink_backend && ! -f build/wink_backend ]]; then \
      cp build/src/wink_backend build/wink_backend; \
    fi \
 && if [[ -f build/wink_backend ]]; then \
      strip build/wink_backend || true; \
    fi

SHELL ["/bin/bash", "-lc"]

RUN set -euo pipefail; \
    runtime_root=/opt/runtime; \
    bin=/src/build/wink_backend; \
    alt_bin=/src/build/src/wink_backend; \
    if [[ ! -f "$bin" && -f "$alt_bin" ]]; then \
      cp "$alt_bin" "$bin"; \
    fi; \
    if [[ ! -f "$bin" ]]; then \
      echo "wink_backend binary not found" >&2; \
      exit 1; \
    fi; \
    install -Dm755 "$bin" "${runtime_root}/usr/local/bin/wink_backend"; \
    mkdir -p "${runtime_root}"; \
    copy_with_links() { \
      local lib="$1"; [[ -e "$lib" ]] || return 0; \
      local lib_path="$(dirname "$lib")"; \
      local dest_path="${lib_path}"; \
      # In Debian 13, /lib is a symlink to /usr/lib, so we need to adjust paths \
      case "$lib_path" in \
        /lib/*) dest_path="/usr${lib_path}" ;; \
        /lib) dest_path="/usr/lib" ;; \
      esac; \
      local dest="${runtime_root}${dest_path}"; \
      mkdir -p "$dest"; \
      cp -a "$lib" "$dest/"; \
      local base="$(basename "$lib")"; \
      case "$base" in \
        *.so*) \
          local dir="$(dirname "$lib")"; \
          local base_no_suffix="${base%%.so*}.so"; \
          for candidate in "${dir}/${base_no_suffix}"*; do \
            [[ -e "$candidate" ]] || continue; \
            cp -a "$candidate" "$dest/"; \
          done; \
        ;; \
      esac; \
    }; \
    collect_deps() { \
      local tmp_seen; tmp_seen=$(mktemp); \
      local tmp_queue; tmp_queue=$(mktemp); \
      printf '%s\n' "$@" > "${tmp_queue}"; \
      while IFS= read -r target; do \
        [[ -n "$target" && -e "$target" ]] || continue; \
        grep -Fxq "$target" "${tmp_seen}" && continue; \
        printf '%s\n' "$target" >> "${tmp_seen}"; \
        lddtree -l "$target" 2>/dev/null | while IFS= read -r dep; do \
          case "$dep" in ""|*"not found"*|linux-vdso.so*) continue ;; \
          esac; \
          [[ -e "$dep" ]] || continue; \
          echo "$dep"; \
          grep -Fxq "$dep" "${tmp_seen}" || printf '%s\n' "$dep" >> "${tmp_queue}"; \
        done; \
      done < "${tmp_queue}"; \
      rm -f "${tmp_queue}" "${tmp_seen}"; \
    }; \
    deps_file=$(mktemp); \
    collect_deps "$bin" | sort -u > "${deps_file}"; \
    while IFS= read -r lib; do \
      [[ -z "$lib" ]] && continue; \
      copy_with_links "$lib"; \
    done < "${deps_file}"; \
    rm -f "${deps_file}"; \
    arch="$(dpkg --print-architecture)"; \
    case "$arch" in \
      amd64)  ldso="/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2" ;; \
      arm64)  ldso="/lib/ld-linux-aarch64.so.1" ;; \
      *) echo "Unsupported arch: $arch"; exit 1 ;; \
    esac; \
    copy_with_links "$ldso"; \
    # In Debian 13, /lib is symlinked to /usr/lib, so ensure the symlink target exists \
    if [[ -d "${runtime_root}/usr/lib" && ! -e "${runtime_root}/lib" ]]; then \
      mkdir -p "$(dirname "${runtime_root}/lib")"; \
      ln -s usr/lib "${runtime_root}/lib" || true; \
    fi; \
    mkdir -p "${runtime_root}/usr/local/lib"; \
    cp -a /usr/local/lib/libaws* "${runtime_root}/usr/local/lib/" 2>/dev/null || true; \
    if [[ -f /etc/ssl/certs/ca-certificates.crt ]]; then \
      install -Dm644 /etc/ssl/certs/ca-certificates.crt "${runtime_root}/etc/ssl/certs/ca-certificates.crt"; \
    fi; \
    install -Dm644 /src/resources/storyboard/prompt_template.md \
      "${runtime_root}/resources/storyboard/prompt_template.md"; \
    install -Dm644 /src/resources/storyboard/system_prompt.txt \
      "${runtime_root}/resources/storyboard/system_prompt.txt"; \
    install -Dm644 /src/resources/storyboard/structured_output_schema.json \
      "${runtime_root}/resources/storyboard/structured_output_schema.json"; \
    test -x "${runtime_root}/usr/local/bin/wink_backend"

RUN apt-get update && apt-get install -y --no-install-recommends busybox-static \
 && install -Dm755 /bin/busybox /opt/runtime/usr/local/bin/busybox \
 && rm -rf /var/lib/apt/lists/*

ARG GRPC_HEALTH_PROBE_VERSION=v0.4.24
ARG TARGETARCH
RUN set -eux; \
    arch="${TARGETARCH:-$(dpkg --print-architecture)}"; \
    case "$arch" in \
      amd64|x86_64) url="https://github.com/grpc-ecosystem/grpc-health-probe/releases/download/${GRPC_HEALTH_PROBE_VERSION}/grpc_health_probe-linux-amd64" ;; \
      arm64|aarch64) url="https://github.com/grpc-ecosystem/grpc-health-probe/releases/download/${GRPC_HEALTH_PROBE_VERSION}/grpc_health_probe-linux-arm64" ;; \
      *) echo "Unsupported arch: $arch"; exit 1 ;; \
    esac; \
    curl -fsSL "$url" -o /usr/local/bin/grpc_health_probe; \
    chmod +x /usr/local/bin/grpc_health_probe; \
    install -Dm755 /usr/local/bin/grpc_health_probe /opt/runtime/usr/local/bin/grpc_health_probe

ARG GRPCURL_VERSION=v1.9.2
RUN set -eux; \
    arch="${TARGETARCH:-$(dpkg --print-architecture)}"; \
    case "$arch" in \
      amd64|x86_64) pkg_arch="x86_64" ;; \
      arm64|aarch64) pkg_arch="arm64" ;; \
      *) echo "Unsupported arch: $arch"; exit 1 ;; \
    esac; \
    version="${GRPCURL_VERSION#v}"; \
    url="https://github.com/fullstorydev/grpcurl/releases/download/${GRPCURL_VERSION}/grpcurl_${version}_linux_${pkg_arch}.tar.gz"; \
    curl -fsSL "$url" -o /tmp/grpcurl.tgz; \
    tar -xzf /tmp/grpcurl.tgz -C /usr/local/bin grpcurl; \
    rm -f /tmp/grpcurl.tgz; \
    chmod +x /usr/local/bin/grpcurl; \
    install -Dm755 /usr/local/bin/grpcurl /opt/runtime/usr/local/bin/grpcurl

FROM gcr.io/distroless/cc-debian13 AS runtime
# Copy runtime files, handling Debian 13 symlink structure
# In Debian 13, /lib, /bin, /sbin are symlinks to /usr/lib, /usr/bin, /usr/sbin
# We need to copy contents carefully to avoid conflicts
COPY --from=build --chown=root:root /opt/runtime/usr/ /usr/
COPY --from=build --chown=root:root /opt/runtime/etc/ /etc/
COPY --from=build --chown=root:root /opt/runtime/resources/ /resources/

ENV LD_LIBRARY_PATH="/usr/local/lib:/usr/lib/x86_64-linux-gnu:/usr/lib/aarch64-linux-gnu"
ENV UPLOADS_DIR="/data/uploads"

RUN ["/usr/local/bin/busybox", "mkdir", "-p", "/data/uploads"]
RUN ["/usr/local/bin/busybox", "chmod", "777", "/data/uploads"]

EXPOSE 50051
ENTRYPOINT ["/usr/local/bin/wink_backend"]
