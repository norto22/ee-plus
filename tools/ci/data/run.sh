#!/bin/bash
# Make the interface data on the build server, from the copies of both games there: tools/ci/data/run.sh [fetch | try]
#
# Without a word it sends the working tree (tracked and new files) and starts "make data" there in a container that
# goes on by itself, without network and with at most EEP_CI_CPUS processor cores (4: the server got too hot with
# more), and heat.sh holds it while a processor is too hot. "fetch" shows how far it is and, when it
# is done, brings the folder to out/data, for: tools/ci/pierre.sh package setup DATA=out/data
# "try" installs build/EE Plus Setup.exe there into a copy of the game and brings pictures of the launcher and the main
# menu to build/try (install_check.py).
# Uses the image "eeplus-build" (pierre.sh makes it) and makes none of its own: the server's Docker disk is small and
# shared, so the containers eeplus-data-* cannot write to it at all, and the tools and the work are in the folders
# data-tools and data-work below the build folder. The game is lent read-only. Finished parts are kept: remove
# data-work to begin again.
set -euo pipefail
cd "$(dirname "$0")/../../.."
HOST=${EEP_CI_HOST:-$(cat tools/ci/host.txt 2>/dev/null || true)}
REMOTE=${EEP_CI_FOLDER:-/mnt/user/appdata/eeplus-build}
[ -n "$HOST" ] || { echo "set EEP_CI_HOST to the build server (user@host), or write it into tools/ci/host.txt" >&2; exit 2; }
SSH=(ssh -o BatchMode=yes "$HOST")
WORK=$REMOTE/data-work TOOLS=$REMOTE/data-tools
RUN="docker run --rm --read-only --tmpfs /tmp:rw,exec,size=8g --cpus ${EEP_CI_CPUS:-4} --cpu-shares 128 --memory 24g${EEP_CI_CORES:+ --cpuset-cpus $EEP_CI_CORES}"
# after a restart of the server its disks may not be there yet: folders made then would lie in its memory, in the way of the disks
"${SSH[@]}" "docker info >/dev/null 2>&1" || { echo "Docker is not running on the build server" >&2; exit 2; }

if [ "${1:-}" = fetch ]; then
    if "${SSH[@]}" "docker inspect eeplus-data-make >/dev/null 2>&1"; then
        "${SSH[@]}" "ls $WORK/out/data/.done; tail -n 3 $WORK/make.log"
        echo "not finished yet"; exit 1
    fi
    "${SSH[@]}" "tail -n 3 $WORK/make.log; test -e $WORK/finished"
    rm -rf out/data.part                                    # an interrupted copy must not look like a whole one
    mkdir -p out/data.part
    "${SSH[@]}" "tar -c -C $WORK/out/data ." | tar -x -C out/data.part
    rm -rf out/data
    mv out/data.part out/data
    exit
fi
if [ "${1:-}" = try ]; then
    TRY=$WORK/try-setup
    "${SSH[@]}" "rm -rf $TRY && mkdir -p $TRY/src $TRY/out"
    git ls-files -co --exclude-standard -z src tools/ci | tar -c --null -T - | "${SSH[@]}" "tar -x -C $TRY/src"
    "${SSH[@]}" "cat > $TRY/Setup.exe" < "build/EE Plus Setup.exe"
    status=0
    "${SSH[@]}" "$RUN --tmpfs /root:rw,exec --name eeplus-data-try --network none -v $TRY:/try -v $REMOTE/game:/game:ro eeplus-build \
        sh -c 'bash /try/src/tools/ci/heat.sh & python3 /try/src/tools/ci/data/install_check.py \"/game/Empire Earth\" /try/Setup.exe /try/out'" || status=$?
    mkdir -p build/try
    "${SSH[@]}" "tar -c -C $TRY/out --exclude=box . ; rm -rf $TRY" | tar -x -C build/try
    exit $status
fi

"${SSH[@]}" "mkdir -p $WORK/src $WORK/out"
if ! "${SSH[@]}" "cat $TOOLS/made-by 2>/dev/null" | cmp -s - tools/ci/data/tools.sh; then
    "${SSH[@]}" "rm -rf $TOOLS && mkdir -p $TOOLS && cat > $WORK/tools.sh && $RUN --name eeplus-data-tools \
        -v $TOOLS:/tools -v $WORK/tools.sh:/tools.sh:ro eeplus-build bash /tools.sh" < tools/ci/data/tools.sh
fi
git ls-files -co --exclude-standard -z src Makefile tools/ci/heat.sh | tar -c --null -T - | "${SSH[@]}" "tar -x -C $WORK/src"
"${SSH[@]}" "rm -f $WORK/finished; $RUN -d --name eeplus-data-make --network none \
    -v $TOOLS:/tools:ro -v $WORK/src:/work/src:ro -v $WORK/out:/work/out -v $WORK:/work/log -v $REMOTE/game:/game:ro \
    -e HOME=/tmp -e PLAYWRIGHT_BROWSERS_PATH=/tools/browsers -e LD_LIBRARY_PATH=/tools/root/usr/lib/x86_64-linux-gnu \
    -e EEP_SR_MODELS=/tools/models -e EEP_DATS=/tools/dats -e 'EEP_GAME=/game/Empire Earth' \
    -e 'EEP_AOC=/game/Empire Earth - The Art of Conquest' -w /work/src eeplus-build \
    sh -c 'bash tools/ci/heat.sh 2> /work/log/heat.log & make -j${EEP_CI_CPUS:-4} data PYTHON=/tools/py/bin/python DATA=/work/out/data > /work/log/make.log 2>&1 && touch /work/log/finished'" >/dev/null
echo "started; tools/ci/data/run.sh fetch brings the result"
