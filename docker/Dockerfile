FROM ghcr.io/linuxserver/baseimage-kasmvnc:ubuntunoble

LABEL org.opencontainers.image.source="https://github.com/uyminhtri/Snapmakerslicer-Vietnam"
LABEL org.opencontainers.image.title="Snapmakerslicer-Vietnam"
LABEL org.opencontainers.image.description="Native C++ Snapmakerslicer-Vietnam (Snapmaker Orca v2.4.3 fork) streamed in the browser via KasmVNC"

ENV TITLE="Snapmakerslicer-Vietnam"

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    curl \
    fonts-dejavu \
    fonts-noto-core \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    libegl1 \
    libgbm1 \
    libgl1 \
    libglu1-mesa \
    libgstreamer1.0-0 \
    libgtk-3-0 \
    libsecret-1-0 \
    libwebkit2gtk-4.1-0 \
    libxkbcommon0 \
    mesa-utils \
    && rm -rf /var/lib/apt/lists/*

COPY appdir /opt/snapmakerslicer-vietnam
COPY root/ /

RUN chmod +x /defaults/autostart /usr/local/bin/snapmakerslicer-vietnam

EXPOSE 3000 3001
VOLUME /config
