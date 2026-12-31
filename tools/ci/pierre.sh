#!/bin/bash
# Run make in the build image on the build server: tools/ci/pierre.sh <target ...> [VAR=value ...]
#
# Sends the working tree (tracked and new files, never ignored ones) and the 3.10.0 baseline commit, runs make in a
# throw-away container without network, and brings build/ back. DATA=<folder> is sent along (package, setup).
# The server is EEP_CI_HOST, or the line in tools/ci/host.txt (not in git): user@host with Docker.
# The game checks draw with one NVIDIA card: EEP_CI_GPU is its number on the server, by default the second one when
# there are two (the first is left to the server's other work). A run has at most EEP_CI_CPUS processor cores (4: the server got too hot with more),
# on the cores EEP_CI_CORES names (a list for --cpuset-cpus), and heat.sh holds it while a processor is too hot.
# match-smoke and trial-onegame also get the interface data made on the server (data-work/out/data, else
# match-data/out/data), read only.
# Creates only the image "eeplus-build", containers named eeplus-build-* and the folder below; nothing else there is
# touched. Software drawing gets 4 threads (one for each of 72 cores is more than a 32-bit program can hold), and a program
# that crashes ends instead of waiting in Wine's debugger. Temporary files and Wine folders stay in memory: the server's Docker disk is small and shared.
# Its other services come first when the processor is busy (--cpu-shares). Each run has its own folder, removed at the end, so runs do not see each other's files.
set -euo pipefail
cd "$(dirname "$0")/../.."
HOST=${EEP_CI_HOST:-$(cat tools/ci/host.txt 2>/dev/null || true)}
REMOTE=${EEP_CI_FOLDER:-/mnt/user/appdata/eeplus-build}
BASELINE=e6aa9bf
[ $# -ge 1 ] || { echo "usage: tools/ci/pierre.sh <make target ...> [VAR=value ...]" >&2; exit 2; }
[ -n "$HOST" ] || { echo "set EEP_CI_HOST to the build server (user@host), or write it into tools/ci/host.txt" >&2; exit 2; }
SSH=(ssh -o BatchMode=yes "$HOST")
ID=$(date +%s)-$$
RUN=$REMOTE/runs/$ID

mkdir -p build
python3 tools/ci/checks.py list
args=() data=
for a in "$@"; do
    case $a in
        DATA=*) data=${a#DATA=}; args+=(DATA=build/data) ;;
        *) args+=("$a") ;;
    esac
done

# after a restart of the server its disks may not be there yet: folders made then would lie in its memory, in the way of the disks
"${SSH[@]}" "docker info >/dev/null 2>&1" || { echo "Docker is not running on the build server" >&2; exit 2; }
"${SSH[@]}" "mkdir -p $REMOTE/image $REMOTE/baseline $REMOTE/game"
if ! "${SSH[@]}" "test -e $REMOTE/baseline/.$BASELINE"; then
    git archive "$BASELINE" | "${SSH[@]}" "tar -x -C $REMOTE/baseline && touch $REMOTE/baseline/.$BASELINE"
fi
if ! "${SSH[@]}" "cat $REMOTE/image/Dockerfile 2>/dev/null" | cmp -s - tools/ci/Dockerfile || ! "${SSH[@]}" "docker image inspect eeplus-build >/dev/null 2>&1"; then
    # the file gets its name only when the image is built: a failed build is tried again
    "${SSH[@]}" "mkdir -p $REMOTE/image/new && cat > $REMOTE/image/new/Dockerfile && docker build -q -t eeplus-build $REMOTE/image/new \
        && mv $REMOTE/image/new/Dockerfile $REMOTE/image/Dockerfile" < tools/ci/Dockerfile
fi
trap '"${SSH[@]}" "docker kill eeplus-build-$ID >/dev/null 2>&1; rm -rf $RUN"' EXIT
tar -c -T build/tree.txt build/tree.txt | "${SSH[@]}" "mkdir -p $RUN && tar -x -C $RUN"
if [ -n "$data" ]; then
    tar -c -C "$data" . | "${SSH[@]}" "mkdir -p $RUN/build/data && tar -x -C $RUN/build/data"
fi

# the game checks and the benchmark draw with one of the server's NVIDIA cards; its 32-bit driver files are lent read-only
card=
case " $* " in *" game-smoke "*|*" bench "*|*" match-smoke "*|*" trial-onegame "*)
    # shellcheck disable=SC2016  # the variables are the server's
    card=$("${SSH[@]}" "WANT=$(printf %q "${EEP_CI_GPU:-}")"'
        docker info 2>/dev/null | grep -q "Runtimes:.* nvidia" && ls /usr/lib/libGLX_nvidia.so.0 >/dev/null 2>&1 || exit 0
        [ -n "$WANT" ] || { WANT=0; [ "$(nvidia-smi -L | wc -l)" -lt 2 ] || WANT=1; }
        echo "--runtime nvidia -e NVIDIA_VISIBLE_DEVICES=$WANT -e NVIDIA_DRIVER_CAPABILITIES=all -e EEP_CARD=1"
        for f in /usr/lib/libGLX_nvidia.so.[0-9]* /usr/lib/libnvidia-*.so.[0-9]*; do
            echo "-v $(readlink -f "$f"):/usr/lib/i386-linux-gnu/$(basename "$f"):ro"
        done' | tr '\n' ' ') ;;
esac
made=
case " $* " in *" match-smoke "*|*" trial-onegame "*)
    # the first of these that is finished (its done-mark for the last part is there); EEP_CI_DATA names another folder
    made=$("${SSH[@]}" "for d in $(printf %q "${EEP_CI_DATA:-$REMOTE/data-work/out/data}") $REMOTE/match-data/out/data; do
            test -e \$d/.done/art && echo \"-v \$d:/work/data:ro\" && break; done; true") ;;
esac
settings=
for v in ${!EEP_MATCH_@}; do settings+=" -e $v=$(printf %q "${!v}")"; done

# the server's shared disk is slow with many small files: the run works on a copy in memory and leaves build/ on the disk
# (without the C tests' programs and pictures: 1 GB that only `make c-tests` there looks at)
# shellcheck disable=SC2016  # the variables are the container's
IN_MEMORY='cp -r /work/sent/. /work/src && cd /work/src || exit 1
bash tools/ci/heat.sh &
make "$@"; s=$?
tar -c --exclude=build/data --exclude=build/scratch --exclude=build/tests build | tar -x -C /work/sent
exit $s'
status=0
"${SSH[@]}" "docker run --rm --name eeplus-build-$ID --network none --cpus ${EEP_CI_CPUS:-4} ${EEP_CI_CORES:+--cpuset-cpus $EEP_CI_CORES} --cpu-shares 128 -e LP_NUM_THREADS=4 -e WINEDLLOVERRIDES=winedbg.exe=d --tmpfs /tmp:rw,exec,size=4g --tmpfs /root:rw,exec,size=4g $card $made $settings --tmpfs /work/src:rw,exec,size=12g -v $RUN:/work/sent -v $REMOTE/baseline:/work/baseline:ro \
    -v $REMOTE/game:/work/game:ro eeplus-build bash -c $(printf %q "$IN_MEMORY") - $(printf '%q ' "${args[@]}")" || status=$?
"${SSH[@]}" "tar -c -C $RUN --exclude=build/data --exclude=build/scratch --exclude=build/tests build" | tar -x
exit $status
