FROM ubuntu:22.04
RUN dpkg --add-architecture i386 \
    && apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends wine wine32 wine64 xvfb xauth ca-certificates \
    && rm -rf /var/lib/apt/lists/*
ENV WINEPREFIX=/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
