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

# Build dependencies from apt: Eigen, flann (+lz4), oneTBB, and clang's OpenMP runtime (ROBIN needs it).
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
        libeigen3-dev libflann-dev liblz4-dev libtbb-dev libomp-19-dev \
 && rm -rf /var/lib/apt/lists/*

# ROBIN (MIT-SPARK's outlier-pruning library). Upstream's CMake FetchContent-downloads the v.1.2.7
# tarball, and ROBIN's own CMake then git-clones pmc (pinned commit) and xenium (branch `main`,
# unpinned). All three are fetched here once from pinned sources (sha256-checked), ROBIN's
# download_project calls are pointed at the local tarballs, and ROBIN is installed as a static,
# uninstrumented prefix (SPEC 6.2 item 19). build.sh uses it via -DUSE_SYSTEM_ROBIN=ON.
ARG ROBIN_VER=1.2.7
ARG ROBIN_SHA256=45b9bfbfea4e5773ba60ad6336773e986b6b5a806f208b95e4c13f774ec92e35
ARG PMC_COMMIT=4bbd40ababd8e925c4e1845c509173afe766b443
ARG PMC_SHA256=003be142014876a76da0d0042350e783f753b6dd6399c5f8a4bf672078c32d3e
ARG XENIUM_COMMIT=1c449ae953ce2a440b0d16c5ed1181d2754860ab
ARG XENIUM_SHA256=3057321e33c30be3a2ff5d0691cc70cdda8da046d73e5b822ccee4c9d12c83d4
RUN set -eux; d=/opt/toolchains/deps/robin-${ROBIN_VER}; dl=/opt/toolchains/deps/robin-${ROBIN_VER}/downloads; \
    mkdir -p "$d/src" "$dl" /tmp/robin-build; \
    curl -fsSL -o "$dl/robin.tar.gz" https://github.com/MIT-SPARK/ROBIN/archive/refs/tags/v.${ROBIN_VER}.tar.gz; \
    curl -fsSL -o "$dl/pmc.tar.gz" https://github.com/MIT-SPARK/pmc/archive/${PMC_COMMIT}.tar.gz; \
    curl -fsSL -o "$dl/xenium.tar.gz" https://github.com/mpoeter/xenium/archive/${XENIUM_COMMIT}.tar.gz; \
    printf '%s  %s\n' "$ROBIN_SHA256" "$dl/robin.tar.gz" "$PMC_SHA256" "$dl/pmc.tar.gz" "$XENIUM_SHA256" "$dl/xenium.tar.gz" | sha256sum -c -; \
    tar -xzf "$dl/robin.tar.gz" --strip-components=1 -C "$d/src"; \
    sed -i -e "s|GIT_REPOSITORY https://github.com/MIT-SPARK/pmc.git|URL $dl/pmc.tar.gz|" \
           -e "s|GIT_REPOSITORY https://github.com/mpoeter/xenium|URL $dl/xenium.tar.gz|" \
           -e "/GIT_TAG  *4bbd40ab/d" -e "/GIT_TAG  *main/d" "$d/src/cmake/DownloadExternal.cmake"; \
    cmake -S "$d/src" -B /tmp/robin-build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF -DPMC_BUILD_SHARED=OFF \
          -DCMAKE_INSTALL_PREFIX="$d" -DCMAKE_CXX_FLAGS="-g -gdwarf-3" -DCMAKE_C_FLAGS="-g -gdwarf-3"; \
    cmake --build /tmp/robin-build -j"$(nproc)"; cmake --install /tmp/robin-build; \
    rm -rf /tmp/robin-build; find "$d" -name '*.so*' -delete; chmod -R a+rX "$d"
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
