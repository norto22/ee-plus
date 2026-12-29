#!/bin/bash
# Fill /tools with what "make data" needs beside the build image: the picture tools, the browser that draws the
# screens, the upscaling models and the DB Editor's table layouts. None of the last two goes into git or into the
# package. run.sh starts this once, in a throw-away container whose own disk is read-only: everything lands in /tools.
set -euo pipefail
export PIP_CACHE_DIR=/tools/tmp/pip PLAYWRIGHT_BROWSERS_PATH=/tools/browsers TMPDIR=/tools/tmp HOME=/tmp
mkdir -p /tools/tmp /tools/apt/lists/partial /tools/apt/cache/archives/partial /tools/root /tools/models /tools/dats

python3 -m venv --without-pip /tools/py
PIP=/tools/tmp/pip-24.3.1-py3-none-any.whl
curl -fsSL -o $PIP https://files.pythonhosted.org/packages/ef/7d/500c9ad20238fcfcb4cb9243eede163594d7020ce87bd9610c9e02771876/pip-24.3.1-py3-none-any.whl
echo "3790624780082365f47549d032f3770eeb2b1e8bd1f7b2e02dace1afa361b4ed  $PIP" | sha256sum -c
/tools/py/bin/python $PIP/pip install -q pillow==11.0.0 numpy==2.2.1 opencv-contrib-python-headless==4.10.0.84 \
    playwright==1.49.1 fonttools==4.55.3 pefile==2024.8.26 capstone==5.0.3
/tools/py/bin/playwright install chromium

# the browser's libraries: downloaded, then unpacked into /tools/root instead of installed
APT=(-o Dir::State::lists=/tools/apt/lists -o Dir::Cache=/tools/apt/cache -o Debug::NoLocking=1 -o APT::Sandbox::User=root)
apt-get "${APT[@]}" update
apt-get "${APT[@]}" install -y --no-install-recommends --download-only libnss3 libnspr4 libatk1.0-0t64 libatk-bridge2.0-0t64 \
    libcups2t64 libdrm2 libxkbcommon0 libxcomposite1 libxdamage1 libxfixes3 libxrandr2 libgbm1 libpango-1.0-0 libcairo2 \
    libasound2t64 libatspi2.0-0t64 libdbus-1-3 libglib2.0-0t64 libx11-6 libxcb1 libxext6 libexpat1 fonts-dejavu-core
for d in /tools/apt/cache/archives/*.deb; do dpkg-deb -x "$d" /tools/root; done

# the upscaling models (Apache-2.0), named by their git blob: the content cannot change
get() {
    curl -fsSL -o "/tools/models/$3" "https://raw.githubusercontent.com/Saafke/$1/master/models/$3"
    test "$(git hash-object "/tools/models/$3")" = "$2"
}
get EDSR_Tensorflow 7087df167eae8865b25b4f6032c819aacde25b8a EDSR_x2.pb
get EDSR_Tensorflow 09b872b26a6ba8d43abe433e65e65477ff8714ea EDSR_x4.pb
get FSRCNN_Tensorflow 2509b0e19b8a45ebce2ba50128e2fcb43ce8589c FSRCNN_x2.pb
get FSRCNN_Tensorflow e9c7815014804a0336960a013a592232d3222c8b FSRCNN_x3.pb

# the EE-modders' DB Editor (GPL-3.0): only its table layouts, read when the data is made
git clone -q --filter=blob:none --no-checkout https://github.com/EE-modders/Empire-Earth---DB-Editor.git /tools/tmp/editor
git -C /tools/tmp/editor checkout -q 4ea60dffe5a1979f2c19cd839a80a97eaf00e1e1
cp "$(find /tools/tmp/editor -type d -path '*EEEditorData/Vanilla' | head -n 1)"/*.dats /tools/dats/
test -e /tools/dats/dbbuttons.dats

rm -rf /tools/tmp /tools/apt
cp "$0" /tools/made-by                                   # last: run.sh starts again when this is missing or older
