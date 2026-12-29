# syntax=docker/dockerfile:1.7
#
# Commit-image Dockerfile (SMALL form, PREFERRED) — builds ON TOP of the org C/C++ base
# image (ghcr.io/savantenvs/base). The base already provides debian + clang/llvm +
# libFuzzer/afl++ + the identities + the build-contract ENV, so this only adds the
# per-commit build (built on top of the prebuilt base, rather than building the toolchain in-image).
#
# Build (from the repo root):
#   DOCKER_BUILDKIT=1 docker build -f mayhem/Dockerfile \
#       --build-arg COMMIT=$(git rev-parse HEAD) \
#       [--build-arg SOURCE_DATE_EPOCH=$(date +%s)] \
#       -t mytag .

# The org base, pinned to a fixed DATE-tagged base (YYYYMMDD; shared by all integrations
# minted against it). Use the current dated tag; pin by digest in production: ...base@sha256:<digest>.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
# SOURCE_DATE_EPOCH stays an ARG (available to build.sh); do NOT bake it as an ENV — an
# empty value breaks clang ("must be a non-negative decimal integer") both here and for
# any in-image rebuild. build.sh unsets it when empty.
ARG SOURCE_DATE_EPOCH

# Sanitizer override: the base exports SANITIZER_FLAGS (ASan+UBSan, halting) as the default.
# To change it for a build (e.g. ASan-only, or add MSan): --build-arg SANITIZER_FLAGS="...".
# Declare it WITHOUT a default (no '='): an undefaulted ARG lets the base ENV flow through to
# build.sh when not passed, and an explicit --build-arg overrides it. (An empty default — `=` —
# would instead shadow the base ENV and silently wipe the sanitizers.)
ARG SANITIZER_FLAGS
# Coverage (optional, off by default): instrument the TEST build to measure how much of the project
# the suite exercises — --build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping".
# Empty by default (no effect on the normal oracle build); build.sh appends it to the test build only.
ARG COVERAGE_FLAGS=
# Build parallelism (optional). build.sh falls back to nproc when unset: --build-arg MAYHEM_JOBS=8
ARG MAYHEM_JOBS=

# If mayhem/build.sh needs EXTRA apt packages, install them as root before the build
# (re-pin to SOURCE_DATE_EPOCH first for reproducibility — repro-sources-list.sh ships
# in the base):
#   USER root
#   RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
#       apt-get update && apt-get install -yq --no-install-recommends <pkgs> \
#    && rm -rf /var/lib/apt/lists/*
#   USER mayhem

# Anything the upstream build would download, or a library apt lacks or ships at the wrong version, is
# built once from pinned source into a static prefix under /opt/toolchains/deps/<name>-<version>/
# (root-owned, world-readable, no .so); build.sh just points at it, e.g. via PKG_CONFIG_PATH
# (SPEC §6.2 item 19). The source stays in $d/src and the build runs out of tree with -gdwarf-3, so
# backtraces show /opt/toolchains/deps/... paths and the harness binary stays DWARF <= 3. Example:
#   USER root
#   ARG JANSSON_VER=2.14.1
#   ARG JANSSON_SHA256=<sha256 of the tarball>
#   RUN d=/opt/toolchains/deps/jansson-${JANSSON_VER} && mkdir -p "$d/src" /tmp/dep-build \
#    && curl -fsSL -o /tmp/dep.tgz \
#         https://github.com/akheron/jansson/releases/download/v${JANSSON_VER}/jansson-${JANSSON_VER}.tar.gz \
#    && echo "${JANSSON_SHA256}  /tmp/dep.tgz" | sha256sum -c - \
#    && tar -xzf /tmp/dep.tgz --strip-components=1 -C "$d/src" && cd /tmp/dep-build \
#    && "$d/src/configure" --prefix="$d" --disable-shared --enable-static CFLAGS="-O2 -g -gdwarf-3" \
#    && make -j"$(nproc)" install \
#    && cd / && rm -rf /tmp/dep-build /tmp/dep.tgz && chmod -R a+rX "$d"
#   USER mayhem

# System build dependencies of the code the harnesses compile (all pinned by the snapshot the base uses).
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
        libyaml-dev libnuma-dev liburing-dev libmimalloc-dev libxxhash-dev \
        libmbedtls-dev liblzf-dev libcurl4-openssl-dev \
 && rm -rf /var/lib/apt/lists/*

# libcyaml at the exact commit upstream's 3rdparty/libcyaml.cmake pins (v1.2.0 + fixes); apt ships 1.4.x, whose
# behaviour differs. Static, uninstrumented, DWARF 3, under the deps prefix (SPEC §6.2 item 19).
USER root
ARG CYAML_COMMIT=227bbe04581541d8e97b7306a81c05fa2894841b
ARG CYAML_SHA256=a3d16004a27425049ebc6c2ed8f761c1ac0af044c659508b73f20a1a45a35019
RUN d=/opt/toolchains/deps/libcyaml-1.2.0 && mkdir -p "$d/src" "$d/lib" "$d/include" /tmp/cy-build \
 && curl -fsSL -o /tmp/cy.tgz https://github.com/tlsa/libcyaml/archive/${CYAML_COMMIT}.tar.gz \
 && echo "${CYAML_SHA256}  /tmp/cy.tgz" | sha256sum -c - \
 && tar -xzf /tmp/cy.tgz --strip-components=1 -C "$d/src" \
 && cp -r "$d/src/." /tmp/cy-build && cd /tmp/cy-build \
 && CFLAGS="-fPIC -O2 -g -gdwarf-3" make -j"$(nproc)" VARIANT=release build/release/libcyaml.a \
 && cp build/release/libcyaml.a "$d/lib/" && cp -r include/cyaml "$d/include/" \
 && cd / && rm -rf /tmp/cy-build /tmp/cy.tgz && chmod -R a+rX "$d"
USER mayhem

# nodejs http_parser at the commit upstream's 3rdparty submodule pins. Source only: it is the code the Prometheus
# request target fuzzes, so build.sh compiles it instrumented (like upstream's 3rdparty/nodejs-http-parser.cmake).
USER root
ARG HTTP_PARSER_COMMIT=ec8b5ee63f0e51191ea43bb0c6eac7bfbff3141d
ARG HTTP_PARSER_SHA256=765a21444322ea2476ca1e3cfeb74d280eeb37f4713cf52d2bf398dabf6e4128
RUN d=/opt/toolchains/deps/nodejs-http-parser-2.9.4 && mkdir -p "$d/src" \
 && curl -fsSL -o /tmp/hp.tgz https://github.com/nodejs/http-parser/archive/${HTTP_PARSER_COMMIT}.tar.gz \
 && echo "${HTTP_PARSER_SHA256}  /tmp/hp.tgz" | sha256sum -c - \
 && tar -xzf /tmp/hp.tgz --strip-components=1 -C "$d/src" && rm -f /tmp/hp.tgz && chmod -R a+rX "$d"
USER mayhem

# t1ha (danielealbano/erthink-t1ha) at the commit of upstream's 3rdparty/t1ha submodule: the hashtable hash that
# upstream's CI and unit tests use (-DUSE_HASH_ALGORITHM_T1HA2=1). Static, uninstrumented, DWARF 3, built with the
# per-file flags of upstream's 3rdparty/t1ha.cmake (minus gcc-only -mno-avx256-split-unaligned-load).
USER root
ARG T1HA_COMMIT=8645727912bf6802ae68288fcdd067e54783758c
ARG T1HA_SHA256=420f71a0179a95bf9baf40b809c86dbf4664b23830ec760a0921b09e6747046b
RUN d=/opt/toolchains/deps/erthink-t1ha-8645727 && mkdir -p "$d/src" "$d/lib" "$d/include" /tmp/t1-build \
 && curl -fsSL -o /tmp/t1.tgz https://github.com/danielealbano/erthink-t1ha/archive/${T1HA_COMMIT}.tar.gz \
 && echo "${T1HA_SHA256}  /tmp/t1.tgz" | sha256sum -c - \
 && tar -xzf /tmp/t1.tgz --strip-components=1 -C "$d/src" && rm -f /tmp/t1.tgz && cd "$d/src/src" \
 && F="-c -ffunction-sections -std=c99 -O3 -g -gdwarf-3 -D_DEFAULT_SOURCE -DNDEBUG -fno-stack-protector -fvisibility=hidden -DT1HA0_RUNTIME_SELECT=1 -DT1HA_USE_INDIRECT_FUNCTIONS=1 -Dt1ha_EXPORTS" \
 && for c in t1ha0 t1ha0_selfcheck t1ha1 t1ha1_selfcheck t1ha2 t1ha2_selfcheck t1ha_selfcheck t1ha_selfcheck_all; do clang $F $c.c -o /tmp/t1-build/$c.o; done \
 && clang $F -mno-avx512f -maes -mavx2 -mbmi -mbmi2 -mfma -mtune=haswell t1ha0_ia32aes_avx2.c -o /tmp/t1-build/t1ha0_ia32aes_avx2.o \
 && clang $F -mno-avx512f -mno-avx2 -mavx -mbmi -mbmi2 -maes t1ha0_ia32aes_avx.c -o /tmp/t1-build/t1ha0_ia32aes_avx.o \
 && clang $F -mno-avx512f -mno-avx2 -mno-avx -maes t1ha0_ia32aes_noavx.c -o /tmp/t1-build/t1ha0_ia32aes_noavx.o \
 && ar rcs "$d/lib/libt1ha.a" /tmp/t1-build/*.o && cp "$d/src/t1ha.h" "$d/include/" \
 && rm -rf /tmp/t1-build && chmod -R a+rX "$d"
USER mayhem

# The libraries upstream's CMake fetches (3rdparty/*.cmake) that its unit tests need, at the versions it pins: mbedtls
# 2.x (apt ships 3.x; the network code uses the 2.x API), hiredis (the tests' Redis client) and sentry-native (built
# without a backend or transport). Static, uninstrumented, DWARF 3, under the deps prefix (SPEC §6.2 item 19);
# build.sh builds all of src/ against them for upstream's unit tests.
USER root
ARG MBEDTLS_SHA256=4fef7de0d8d542510d726d643350acb3cdb9dc76ad45611b59c9aa08372b4213
ARG HIREDIS_COMMIT=c14775b4e48334e0262c9f168887578f4a368b5d
ARG HIREDIS_SHA256=b3bcf2148941d9e578b0dfa29b1869abfefdf8f5e2c03ff636d301ec0bec10ed
ARG SENTRY_SHA256=028b24c9fc8d464abb5fbf319d3875f254a60d3d4547a81b3b382ae33c8a44e4
RUN d=/opt/toolchains/deps/mbedtls-2.28.8 && mkdir -p "$d/src" /tmp/mb-build \
 && curl -fsSL -o /tmp/mb.tgz https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/v2.28.8.tar.gz \
 && echo "${MBEDTLS_SHA256}  /tmp/mb.tgz" | sha256sum -c - \
 && tar -xzf /tmp/mb.tgz --strip-components=1 -C "$d/src" && rm -f /tmp/mb.tgz \
 && cmake -S "$d/src" -B /tmp/mb-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS="-g -gdwarf-3 -fPIC" \
      -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DUSE_STATIC_MBEDTLS_LIBRARY=ON \
      -DCMAKE_INSTALL_PREFIX="$d" \
 && cmake --build /tmp/mb-build && cmake --install /tmp/mb-build && rm -rf /tmp/mb-build && chmod -R a+rX "$d"
RUN d=/opt/toolchains/deps/hiredis-1.1.0 && mkdir -p "$d/src" "$d/lib" \
 && curl -fsSL -o /tmp/hr.tgz https://github.com/redis/hiredis/archive/${HIREDIS_COMMIT}.tar.gz \
 && echo "${HIREDIS_SHA256}  /tmp/hr.tgz" | sha256sum -c - \
 && tar -xzf /tmp/hr.tgz --strip-components=1 -C "$d/src" && rm -f /tmp/hr.tgz \
 && make -C "$d/src" -j"$(nproc)" libhiredis.a CFLAGS="-g -gdwarf-3 -O2 -fPIC" \
 && cp "$d/src/libhiredis.a" "$d/lib/" && chmod -R a+rX "$d"
RUN d=/opt/toolchains/deps/sentry-native-0.7.17 && mkdir -p "$d/src" /tmp/se-build \
 && curl -fsSL -o /tmp/se.tgz https://github.com/getsentry/sentry-native/archive/refs/tags/0.7.17.tar.gz \
 && echo "${SENTRY_SHA256}  /tmp/se.tgz" | sha256sum -c - \
 && tar -xzf /tmp/se.tgz --strip-components=1 -C "$d/src" && rm -f /tmp/se.tgz \
 && cmake -S "$d/src" -B /tmp/se-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS="-g -gdwarf-3 -fPIC" \
      -DSENTRY_BACKEND=none -DSENTRY_TRANSPORT=none -DSENTRY_BUILD_SHARED_LIBS=OFF -DSENTRY_BUILD_TESTS=OFF \
      -DSENTRY_BUILD_EXAMPLES=OFF -DCMAKE_INSTALL_PREFIX="$d" \
 && cmake --build /tmp/se-build && cmake --install /tmp/se-build && rm -rf /tmp/se-build && chmod -R a+rX "$d"
USER mayhem

# Catch2 at the version upstream's tests/unit_tests/CMakeLists.txt pins (v3.3.2: later ones break REQUIRE from
# other threads). Static, built with the image's compiler, DWARF 3, under the deps prefix (SPEC §6.2 item 19);
# build.sh compiles upstream's unit tests against it.
USER root
ARG CATCH2_SHA256=8361907f4d9bff3ae7c1edb027f813659f793053c99b67837a0c0375f065bae2
RUN d=/opt/toolchains/deps/catch2-3.3.2 && mkdir -p "$d/src" /tmp/c2-build \
 && curl -fsSL -o /tmp/c2.tgz https://github.com/catchorg/Catch2/archive/refs/tags/v3.3.2.tar.gz \
 && echo "${CATCH2_SHA256}  /tmp/c2.tgz" | sha256sum -c - \
 && tar -xzf /tmp/c2.tgz --strip-components=1 -C "$d/src" && rm -f /tmp/c2.tgz \
 && cmake -S "$d/src" -B /tmp/c2-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$d" \
      -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS="-g -gdwarf-3" -DCATCH_BUILD_TESTING=OFF -DCATCH_INSTALL_DOCS=OFF \
 && cmake --build /tmp/c2-build && cmake --install /tmp/c2-build \
 && rm -rf /tmp/c2-build && chmod -R a+rX "$d"
USER mayhem

# Source enters from the build CONTEXT (the CI checkout): the FULL repo (incl. .git
# history) is copied to /mayhem as `mayhem`; build.sh builds in place.
USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

# Anything a Dockerfile step materializes into the tree (downloaded fixtures, generated headers,
# vendored deps) MUST be committed or (re)created by build.sh: rlenv's patch grader runs
# `git clean -ffdX` before every graded build, so a gitignored, untracked file is gone by then and
# every honest patch scores zero (SPEC §6.2 item 16; verify-repo.sh checks it).
#
# OPTIONAL compile-cache pre-fill (SPEC §6.2 item 18). Bases minted with /opt/mayhem/ccache/prefill
# run the build under rlenv's pinned ccache, so the patch grader's first (otherwise cold) rebuild is
# warm — this is what keeps large C/C++ targets inside the build time limit. Older bases fall back to
# the plain build; a missing or stale pre-fill only costs a cold cache. Never enable ccache in
# build.sh or via ENV/PATH, and keep the compiler resolving by name (CC=clang) or nothing is cached.
RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

# Run the project's functional tests at build time IF the repo ships them (mayhem/test.sh is
# optional — omit it only when the repo has no tests meaningful for RL). A failing suite fails the
# image build, so the commit image is guaranteed to build AND pass its own tests.
RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh — repo ships no functional tests"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
