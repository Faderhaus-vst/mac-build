# Bau-Umgebung fuer die Linux-Version. Ubuntu 22.04 = glibc 2.35: laeuft damit auf allen neueren Distributionen.
FROM ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      g++ cmake ninja-build pkg-config git ca-certificates file dpkg-dev desktop-file-utils \
      libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev \
      libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev \
      libcurl4-openssl-dev libgl1-mesa-dev \
      xvfb xauth xdotool imagemagick x11-utils openbox xdg-utils fonts-dejavu-core \
    && rm -rf /var/lib/apt/lists/*
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends libxi-dev libegl-dev libglu1-mesa-dev mesa-common-dev curl procps ccache && rm -rf /var/lib/apt/lists/*
# Tests der Grafik- und Video-Plugins: Software-OpenGL (Mesa), ffmpeg, PulseAudio-Werkzeuge
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends ffmpeg libgl1-mesa-dri libegl-mesa0 libegl1 pulseaudio-utils zip && rm -rf /var/lib/apt/lists/*
# Vocal Chain und Audio Splitter: PulseAudio/PipeWire-Anbindung und ihr Tontest (linux/apps/audio-test.sh)
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends libpulse-dev pulseaudio sox && rm -rf /var/lib/apt/lists/*
