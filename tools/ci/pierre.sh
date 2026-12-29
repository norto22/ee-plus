#!/bin/bash
# Run make in the build image on the build server: tools/ci/pierre.sh <target ...> [VAR=value ...]
#
# Sends the working tree (tracked and new files, never ignored ones) and the 3.10.0 baseline commit, runs make in a
# throw-away container without network, and brings build/ back. DATA=<folder> is sent along (package, setup).
# The server is EEP_CI_HOST, or the line in tools/ci/host.txt (not in git): user@host with Docker.
# Creates only the image "eeplus-build", containers named eeplus-build-* and the folder below; nothing else there is
# touched. Temporary files and Wine folders stay in memory: the server's Docker disk is small and shared.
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

# the game check and the benchmark draw with the server's NVIDIA card when there is one; its 32-bit driver files are lent read-only
card=
case " $* " in *" game-smoke "*|*" bench "*)
    # shellcheck disable=SC2016  # the variables are the server's
    card=$("${SSH[@]}" 'docker info 2>/dev/null | grep -q "Runtimes:.* nvidia" && ls /usr/lib/libGLX_nvidia.so.0 >/dev/null 2>&1 || exit 0
        echo "--runtime nvidia -e NVIDIA_VISIBLE_DEVICES=all -e NVIDIA_DRIVER_CAPABILITIES=all -e EEP_CARD=1"
        for f in /usr/lib/libGLX_nvidia.so.[0-9]* /usr/lib/libnvidia-*.so.[0-9]*; do
            echo "-v $(readlink -f "$f"):/usr/lib/i386-linux-gnu/$(basename "$f"):ro"
        done' | tr '\n' ' ') ;;
esac

status=0
"${SSH[@]}" "docker run --rm --name eeplus-build-$ID --network none --cpu-shares 128 --tmpfs /tmp:rw,exec,size=4g --tmpfs /root:rw,exec,size=4g $card -v $RUN:/work/src -v $REMOTE/baseline:/work/baseline:ro \
    -v $REMOTE/game:/work/game:ro eeplus-build make $(printf '%q ' "${args[@]}")" || status=$?
"${SSH[@]}" "tar -c -C $RUN --exclude=build/data --exclude=build/scratch build" | tar -x
exit $status
