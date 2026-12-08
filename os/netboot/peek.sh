#!/usr/bin/env bash
# peek.sh IMG CMD ARGS... - run ELKS mfs on a raw minix image (debug helper)
HERE=$(cd "$(dirname "$0")" && pwd)
exec "$HERE/../elks/elks/tools/bin/mfs" "$@"
