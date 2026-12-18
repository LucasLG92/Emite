#!/bin/sh
SRCROOT=`git rev-parse --show-toplevel`
CFG="$SRCROOT/src/tools/uncrustify.cfg"
echo "srcroot: $SRCROOT"
cd "$SRCROOT" || exit 1
uncrustify -c "$CFG" --no-backup `git ls-tree --name-only -r HEAD | grep \\\.[ch]$ | grep -v gvdb | grep -v build/`
