# syntax=docker/dockerfile:1
# Meridian 59's server, blakserv, as Meridian59/Meridian59 has it at
# UPSTREAM_COMMIT: the server, its compiled game code, strings and rooms, with
# no changes to the source.  Game port 5959; maintenance port 9998, which takes
# commands without a password, so never publish it beyond the local machine.
#
# The weekly upstream merge sets UPSTREAM_COMMIT (tools/cmd/ci upstream-sync).

ARG UPSTREAM=https://github.com/Meridian59/Meridian59.git
ARG UPSTREAM_COMMIT=4722cb683cfb105c72e0157b0ede056666aee85e

FROM debian:trixie-slim@sha256:8aa5a7bf5a1955bddbe7d74fcdd0b91ab30e74362a8b73af672b0481b35b44a0 AS build
ARG UPSTREAM
ARG UPSTREAM_COMMIT
RUN apt-get update \
 && apt-get install -y --no-install-recommends build-essential flex bison ca-certificates git \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
RUN git init -q && git fetch -q --depth 1 "${UPSTREAM}" "${UPSTREAM_COMMIT}" && git checkout -q FETCH_HEAD
# The compiler for the game code, then the game code (the server's .bof and the
# .rsc strings, which its makefiles put in run/server), then the server.  The
# makedirs targets come first: under -j they race the first compile.
RUN make -C blakcomp -f makefile.linux RELEASE=1 makedirs \
 && make -C blakcomp -f makefile.linux RELEASE=1 -j"$(nproc)" \
 && make -C kod -f makefile.linux RELEASE=1 \
 && make -C blakserv -f makefile.linux RELEASE=1 makedirs \
 && make -C blakserv -f makefile.linux RELEASE=1 -j"$(nproc)" \
 && find . -name blakserv -type f -perm -u+x -exec cp {} /tmp/blakserv \; -quit \
 && test -x /tmp/blakserv && ls run/server/loadkod/*.bof run/server/rsc/*.rsc > /dev/null

# The image's entry point (cmd/m59server), built on the builder's own
# architecture for the image's, as one static program.
FROM --platform=$BUILDPLATFORM golang:1.27-trixie@sha256:0265811751813d84b20ece57dc7af6c2f9832595c5e8dc3d138f05aca9f9bf28 AS entrypoint
ARG TARGETOS
ARG TARGETARCH
WORKDIR /src
COPY go.mod ./
COPY cmd/ cmd/
COPY internal/ internal/
RUN CGO_ENABLED=0 GOOS="${TARGETOS}" GOARCH="${TARGETARCH}" GOTOOLCHAIN=local \
    go build -trimpath -ldflags="-s -w" -o /m59server ./cmd/m59server

FROM debian:trixie-slim@sha256:8aa5a7bf5a1955bddbe7d74fcdd0b91ab30e74362a8b73af672b0481b35b44a0
ARG UPSTREAM
ARG UPSTREAM_COMMIT
RUN apt-get update \
 && apt-get install -y --no-install-recommends libstdc++6 \
 && rm -rf /var/lib/apt/lists/* \
 && useradd --create-home --uid 1000 blakserv
WORKDIR /m59
COPY --from=build /tmp/blakserv /m59/blakserv
COPY --from=build /src/run/server/ /m59/
COPY --from=build /src/resource/rooms/ /m59/rooms/
COPY --from=build /src/kod/kodbase.txt /m59/kod/kodbase.txt
COPY --from=build /src/kod/include/blakston.khd /m59/kod/include/blakston.khd
COPY --from=build /src/LICENSE /m59/LICENSE
COPY --from=entrypoint /m59server /m59/m59server
RUN /m59/m59server configure \
 && find /m59 -name .gitignore -delete \
 && mkdir -p /m59/channel /m59/savegame /m59/memmap \
 && chown -R blakserv:blakserv /m59
USER blakserv
VOLUME /m59/savegame
EXPOSE 5959 9998
LABEL org.opencontainers.image.title="blakserv" \
      org.opencontainers.image.description="Meridian 59's server as Meridian59/Meridian59 has it, unmodified, to play against locally" \
      org.opencontainers.image.source="https://github.com/Meridian59-crossplatform/Meridian59-crossplatform" \
      org.opencontainers.image.licenses="GPL-2.0-only" \
      io.github.meridian59-crossplatform.upstream="${UPSTREAM}" \
      io.github.meridian59-crossplatform.upstream-commit="${UPSTREAM_COMMIT}"
# Healthy once the game port (5959, 0x1747) listens; connecting to it would
# put a line in the server's log every time.
HEALTHCHECK --interval=5s --timeout=3s --start-period=60s --retries=12 \
  CMD ["grep", "-qs", ":1747 [0:]*:0000 0A", "/proc/net/tcp", "/proc/net/tcp6"]
ENTRYPOINT ["/m59/m59server"]
CMD ["run"]
