# The one place every build and check runs (tools/ci/pierre.sh builds and starts it).
FROM ubuntu:24.04@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09

ENV DEBIAN_FRONTEND=noninteractive LANG=C.UTF-8 WINEDEBUG=-all RUFF_VERSION=0.8.4 PWSH_VERSION=7.4.6

# apt syncs to disk after every step; on Pierre's Docker disk that takes most of an hour, and an image does not
# need it: eatmydata turns the syncing off
RUN dpkg --add-architecture i386 \
 && apt-get update \
 && apt-get install -y --no-install-recommends eatmydata \
 && eatmydata apt-get install -y --no-install-recommends \
      make git ca-certificates curl binutils file procps \
      gcc-mingw-w64-i686-win32 binutils-mingw-w64-i686 nsis \
      wine wine32:i386 xvfb xauth x11-utils imagemagick \
      libgl1:i386 libglx-mesa0:i386 libvulkan1:i386 \
      python3 python3-pil python3-numpy python3-pytest \
      cppcheck shellcheck \
      libicu74 libssl3t64 \
 && rm -rf /var/lib/apt/lists/*

RUN curl -fsSL -o /tmp/ruff.tgz "https://github.com/astral-sh/ruff/releases/download/${RUFF_VERSION}/ruff-x86_64-unknown-linux-gnu.tar.gz" \
 && curl -fsSL -o /tmp/pwsh.tgz "https://github.com/PowerShell/PowerShell/releases/download/v${PWSH_VERSION}/powershell-${PWSH_VERSION}-linux-x64.tar.gz" \
 && echo "c4e6591ae1bb4f15c09c9022b7bfc57e1c3a567acdc9cd76021cd1304b5868c3  /tmp/ruff.tgz" | sha256sum -c \
 && echo "6f6015203c47806c5cc444c19d8ed019695e610fbd948154264bf9ca8e157561  /tmp/pwsh.tgz" | sha256sum -c \
 && tar -xz --strip-components=1 -C /usr/local/bin -f /tmp/ruff.tgz ruff-x86_64-unknown-linux-gnu/ruff \
 && mkdir -p /opt/pwsh && tar -xz -C /opt/pwsh -f /tmp/pwsh.tgz && rm /tmp/ruff.tgz /tmp/pwsh.tgz \
 && chmod +x /opt/pwsh/pwsh && ln -s /opt/pwsh/pwsh /usr/local/bin/pwsh

RUN apt-get update && eatmydata apt-get install -y --no-install-recommends xdotool && rm -rf /var/lib/apt/lists/*

# the game closes at start-up when Windows has no sound device: a silent one
RUN printf 'pcm.!default { type null }\nctl.!default { type null }\n' > /etc/asound.conf

# Direct3D 11 on the graphics card, for make game-smoke (pierre.sh passes the card on when the server has one)
RUN curl -fsSL -o /tmp/dxvk.tgz https://github.com/doitsujin/dxvk/releases/download/v2.7.1/dxvk-2.7.1.tar.gz \
 && echo "d85ce7c79f57ecd765aaa1b9e7007cb875e6fde9f6d331df799bce73d513ce87  /tmp/dxvk.tgz" | sha256sum -c \
 && mkdir -p /opt/dxvk && tar -xz --strip-components=2 -C /opt/dxvk -f /tmp/dxvk.tgz dxvk-2.7.1/x32/d3d11.dll dxvk-2.7.1/x32/dxgi.dll \
 && rm /tmp/dxvk.tgz

ENV EEP_IN_IMAGE=1
WORKDIR /work/src
