FROM ghcr.io/linuxserver/baseimage-selkies:ubuntunoble

LABEL org.opencontainers.image.source="https://github.com/uyminhtri/Snapmakerslicer-Vietnam"
LABEL org.opencontainers.image.title="Snapmakerslicer-Vietnam"
LABEL org.opencontainers.image.description="Native C++ Snapmakerslicer-Vietnam (Snapmaker Orca v2.4.3 fork) streamed in the browser via Selkies"

ENV TITLE="Snapmakerslicer-Vietnam" \
    PIXELFLUX_WAYLAND=false \
    LANG=en_US.UTF-8 \
    LC_ALL=en_US.UTF-8 \
    SSL_CERT_FILE=/etc/ssl/certs/ca-certificates.crt

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    at-spi2-core \
    ca-certificates \
    curl \
    dbus-x11 \
    fonts-dejavu \
    fonts-noto-core \
    gstreamer1.0-alsa \
    gstreamer1.0-gl \
    gstreamer1.0-gtk3 \
    gstreamer1.0-plugins-bad \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    gstreamer1.0-x \
    libcurl4t64 \
    libegl1 \
    libfuse2t64 \
    libgbm1 \
    libgl1 \
    libgl1-mesa-dri \
    libglew2.2 \
    libglu1-mesa \
    libglvnd0 \
    libglx0 \
    libgstreamer-plugins-bad1.0-0 \
    libgstreamer1.0-0 \
    libgtk-3-0 \
    libjavascriptcoregtk-4.1-0 \
    libmspack0t64 \
    libopengl0 \
    libosmesa6 \
    libsecret-1-0 \
    libwayland-client0 \
    libwayland-egl1 \
    libwebkit2gtk-4.1-0 \
    libxkbcommon0 \
    locales \
    mesa-utils \
    x11-utils \
    xdg-utils \
    xterm \
    && locale-gen en_US.UTF-8 en_GB.UTF-8 \
    && rm -rf /var/lib/apt/lists/*

COPY appdir /opt/snapmakerslicer-vietnam
COPY root/ /

RUN chmod -R a+rX /opt/snapmakerslicer-vietnam && \
    find /opt/snapmakerslicer-vietnam -type d -exec chmod 755 {} + && \
    if [ -f /opt/snapmakerslicer-vietnam/AppRun ]; then chmod 755 /opt/snapmakerslicer-vietnam/AppRun; fi && \
    if [ -d /opt/snapmakerslicer-vietnam/bin ]; then chmod 755 /opt/snapmakerslicer-vietnam/bin/*; fi && \
    if [ -d /opt/snapmakerslicer-vietnam/libexec ]; then chmod 755 /opt/snapmakerslicer-vietnam/libexec/*; fi && \
    chmod 755 /defaults/autostart /defaults/autostart_wayland /usr/local/bin/snapmakerslicer-vietnam

EXPOSE 3000 3001
VOLUME /config
