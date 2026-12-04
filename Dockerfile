# syntax=docker/dockerfile:1

FROM archlinux:base@sha256:375a401bb3c6376b37f40b6dfa25067db37ec78d0b7af67ae6315f43a0184a9d AS base

# Use one signed repository snapshot for the build and runtime packages.
RUN printf '%s\n' 'Server = https://archive.archlinux.org/repos/2026/11/27/$repo/os/$arch' \
    > /etc/pacman.d/mirrorlist

FROM base AS runtime-deps
RUN --mount=type=cache,id=flashcards-arch-20261127,target=/var/cache/pacman/pkg,sharing=locked \
    pacman -Syu --disable-download-timeout --noconfirm --needed \
        archlinux-keyring gcc-libs jsoncpp openssl sqlite util-linux-libs zlib

FROM runtime-deps AS build-deps
RUN --mount=type=cache,id=flashcards-arch-20261127,target=/var/cache/pacman/pkg,sharing=locked \
    pacman -Syu --disable-download-timeout --noconfirm --needed \
        ca-certificates cmake gcc git gtest ninja pkgconf python python-jsonschema

# Keep dependency layers independent of source edits. Cache the complete Ninja
# output as a BuildKit layer, not individual compiler outputs/BMIs.
FROM build-deps AS source
WORKDIR /source
COPY CMakeLists.txt CMakePresets.json dev ./
COPY cmake/ cmake/
COPY libs/ libs/
COPY src/ src/
COPY examples/ examples/
COPY migrations/ migrations/
COPY tests/ tests/
COPY tools/ tools/
COPY docs/openapi-info.json docs/
COPY docs/site/openapi.yaml docs/site/
FROM source AS unit-build
RUN ./dev --preset ci-unit --jobs 4 test --prepare-only --suite '^unit$'

FROM unit-build AS unit-checks
RUN ./dev --preset ci-unit --jobs 2 test --suite '^unit$'

FROM scratch AS unit-evidence
COPY --from=unit-checks /source/build/ci-unit/Testing/selected-inventory.json /
COPY --from=unit-checks /source/build/ci-unit/Testing/selected-results.xml /
COPY --from=unit-checks /source/build/ci-unit/Testing/Temporary/LastTest.log /

FROM source AS build
RUN ./dev --preset ci --jobs 4 build

FROM build AS checks
RUN ./dev --preset ci --jobs 2 test --full

# Non-publishing feature matrix. Only sender modes explicitly opt into the
# digest-verified upstream archive; provider-free sync never downloads it.
FROM build AS optional-checks
ARG FEATURE_PRESET=workflow-sync
RUN case "$FEATURE_PRESET" in \
        workflow-sync) ./dev --preset workflow-sync --jobs 2 build ;; \
        execution|workflow-execution) ./dev --preset "$FEATURE_PRESET" --jobs 2 build -D CQRS_STDEXEC_FETCH=ON ;; \
        *) echo "Unsupported optional preset: $FEATURE_PRESET" >&2; exit 2 ;; \
    esac && ./dev --preset "$FEATURE_PRESET" --jobs 2 test --full

FROM scratch AS check-evidence
COPY --from=checks /source/build/ci/Testing/results.xml /
COPY --from=checks /source/build/ci/Testing/inventory.json /
COPY --from=checks /source/build/ci/Testing/Temporary/LastTest.log /

FROM build AS formatting
RUN --mount=type=cache,id=flashcards-arch-20261127,target=/var/cache/pacman/pkg,sharing=locked \
    pacman -Syu --disable-download-timeout --noconfirm --needed clang
COPY .clang-format .clang-format-ignore ./
RUN ./dev --preset ci format --check

FROM build AS analysis
RUN ./dev --preset ci --jobs 2 lint --engine gcc --suite backend

FROM checks AS install
RUN ./dev --preset ci --jobs 2 install --component runtime --prefix /opt/flashcards

FROM runtime-deps AS runtime
RUN install -d -o 10001 -g 10001 /data

COPY --from=install /opt/flashcards/bin/flashcards-server /opt/flashcards/bin/flashcards-server
COPY --from=install /opt/flashcards/share/flashcards/migrations /opt/flashcards/share/flashcards/migrations

ENV FLASHCARDS_HOST=0.0.0.0 \
    FLASHCARDS_PORT=8080 \
    FLASHCARDS_DB=/data/flashcards.db \
    FLASHCARDS_MIGRATIONS=/opt/flashcards/share/flashcards/migrations

USER 10001:10001
WORKDIR /data
EXPOSE 8080
VOLUME ["/data"]
ENTRYPOINT ["/opt/flashcards/bin/flashcards-server"]
