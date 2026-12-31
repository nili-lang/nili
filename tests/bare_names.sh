#!/bin/sh
# names that are a thread local in one part of a program and have no type in another. old ld refuses those, but only when
# the parts come in the wrong order, so linking one does not show it. prints them, nothing is right.
# usage: tests/bare_names.sh CACHE, on linux
command -v readelf > /dev/null 2>&1 || exit 0
find "$1" -name 'nili-part-*' | while read -r f; do readelf -sW "$f" 2> /dev/null; done | awk '
    $8 !~ /^nili\./ { next }
    $4 == "TLS" { local[$8] = 1 }
    $4 == "NOTYPE" { bare[$8] = 1 }
    END { for (name in local) { some = 1; if (name in bare) print name } if (!some) print "no thread local at all" }'
