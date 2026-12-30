#!/bin/sh
# what agents and scripts read: nili check --json, nili test and the nili mcp server. each case's output and exit
# code is compared with tests/tools/<case>.want
nili=$(cd "$(dirname "${1:-build/nili}")" && pwd)/$(basename "${1:-build/nili}")
cd tests/tools || exit 1
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
failed=0

case_() {
    name=$1
    shift
    "$@" > "$tmp/$name" 2>&1
    echo "exit $?" >> "$tmp/$name"
    if ! diff "$name.want" "$tmp/$name" > "$tmp/diff"; then
        echo "FAIL tools $name:"
        cat "$tmp/diff"
        failed=1
    fi
}

mcp() {
    printf '%s\n' \
        '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}' \
        '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
        '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"nili_check","arguments":{"path":"bad.nili"}}}' \
        '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"nili_run","arguments":{"path":"tests.nili","args":["x"]}}}' \
        '{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"nili_test","arguments":{"path":"tests.nili"}}}' \
        '{"jsonrpc":"2.0","id":5,"method":"nothing"}' \
        '{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"nili_docs","arguments":{"module":"nope"}}}' \
        '{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"nili_info","arguments":{"path":"tests.nili","line":6,"column":8}}}' \
        '{"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"nili_caps","arguments":{"path":"caps.nili","deny":"network,files"}}}' | "$nili" mcp | sed 's/"version":"[0-9.]*"/"version":"x"/'
}

case_ usage "$nili"
case_ check "$nili" check --json bad.nili
case_ missing "$nili" check --json missing.nili
case_ warn env NO_COLOR=1 "$nili" check warn.nili
case_ warn_json "$nili" check --json warn.nili
case_ test "$nili" test tests.nili
case_ test_json "$nili" test --json tests.nili
case_ asserts "$nili" test asserts.nili
case_ test_name "$nili" test tests.nili add
case_ test_name_json "$nili" test --json tests.nili add
case_ test_name_none "$nili" test tests.nili nope
case_ cover "$nili" test --coverage cover.nili
case_ cover_json "$nili" test --json --coverage cover.nili area
case_ cover_lcov sh -c '"$1" test --coverage="$2/lcov.info" cover.nili > /dev/null; cat "$2/lcov.info"' x "$nili" "$tmp"
case_ bench sh bench.sh "$nili" "$tmp/bench.d"
case_ bench_none "$nili" bench tests.nili
case_ profile sh profile.sh "$nili" "$tmp/profile.d"
case_ mcp mcp
case_ hang env NILI_TIME_LIMIT=1 "$nili" test hang.nili
case_ hang_json env NILI_TIME_LIMIT=1 "$nili" test --json hang.nili
case_ docs "$nili" docs random
case_ outline "$nili" outline tests.nili
case_ info "$nili" info tests.nili 6:8
case_ info_none "$nili" info tests.nili 1:80
case_ caps "$nili" caps caps.nili
case_ caps_deny "$nili" caps --deny programs,unchecked caps.nili
case_ caps_json "$nili" caps --json caps.nili
case_ caps_more "$nili" caps caps_more.nili
case_ caps_new "$nili" caps caps_new.nili
case_ caps_listen "$nili" caps --deny network caps_listen.nili
case_ caps_none "$nili" caps tests.nili
case_ caps_bad "$nili" caps --deny web caps.nili
case_ new sh -c 'cd "$1" && "$2" new demo && "$2" test demo/main.nili && "$2" new demo 2> /dev/null' x "$tmp" "$nili"
# a second time it brings an old one up to date
case_ skill sh -c 'mkdir "$1/old" && cd "$1/old" && "$2" skill && echo old > .claude/skills/nili/SKILL.md && "$2" skill &&
    for d in .agents .claude ../demo/.agents ../demo/.claude; do cmp "$d/skills/nili/SKILL.md" "$3" || exit 1; done' x "$tmp" "$nili" "$(cd ../../skills/nili && pwd)/SKILL.md"
# shortcut: the windows runner has no git, so nili get is only tested where there is one
command -v git > /dev/null && case_ pkg sh -c 'sh pkg.sh "$1" "$2" 2>&1 | sed "s/[0-9a-f]\{40\}/<commit>/g"' x "$nili" "$tmp"
# shortcut: file:// urls of the paths msys2 gives are only made right in pkg.sh, so windows skips this one
command -v git > /dev/null && ! command -v cygpath > /dev/null && case_ add sh -c 'sh add.sh "$1" "$2/add.d" 2>&1 |
    sed -E "s/[0-9a-f]{40}/<commit>/g; s#$2/add.d#<dir>#g; s#> $1#> nili#; / needs /!{/^(fatal|warning|Please make|and the repo|$)/d;}; s/@(main|master)$/@<branch>/; s/^bare (main|master)/bare <branch>/"' x "$nili" "$tmp"
command -v git > /dev/null && ! command -v cygpath > /dev/null && case_ workspace sh -c 'NO_COLOR=1 sh workspace.sh "$1" "$2/workspace.d" 2>&1 |
    sed -E "s/[0-9a-f]{40}/<commit>/g; s#$2/workspace.d#<dir>#g; s#> $1#> nili#"' x "$nili" "$tmp"
for t in packages install publish; do
    command -v git > /dev/null && ! command -v cygpath > /dev/null && case_ $t sh -c 'NO_COLOR=1 sh $3.sh "$1" "$2/$3.d" 2>&1 |
        sed -E "s/value=[^ ]*/value=<text>/; s/[0-9a-f]{40}/<commit>/g; s/-[0-9a-f]{16}-/-<url>-/; s/[0-9a-f]{8} -> [0-9a-f]{8}$/<old> -> <new>/; s#(/private)?$2/$3.d#<dir>#g; s#> $1#> nili#; /^(fatal|warning|Please make|and the repo)/{/ needs /!d;}; s/^loud (main|master)/loud <branch>/; s/content\":\"[^\"]*/content\":\"<text>/"' x "$nili" "$tmp" $t
done
case_ project sh -c 'NO_COLOR=1 sh project.sh "$1" "$2" 2>&1 | sed "s#> $1#> nili#"' x "$nili" "$tmp/project.d"
case_ replay sh replay.sh "$nili" "$tmp/replay.d"
case_ debug sh debug.sh "$nili" "$tmp/dbg_d"
# shortcut: only where they are, the macos runner has lldb and the windows one neither
command -v gdb > /dev/null && case_ debug_gdb sh debug.sh "$nili" "$tmp/dbg_d" gdb
command -v lldb > /dev/null && [ "$(uname)" = Darwin ] && case_ debug_lldb sh debug.sh "$nili" "$tmp/dbg_d" lldb
case_ hook_bad sh -c 'echo "{\"tool_name\":\"Edit\",\"tool_input\":{\"file_path\":\"bad.nili\"}}" | NO_COLOR=1 "$1" hook' x "$nili"
case_ hook_good sh -c 'echo "{\"tool_name\":\"Write\",\"tool_input\":{\"file_path\":\"tests.nili\"}}" | "$1" hook' x "$nili"
case_ hook_other sh -c 'echo "{\"tool_input\":{\"file_path\":\"notes.md\"}}" | "$1" hook' x "$nili"

[ "$failed" = 0 ] && echo "tools tests passed"
exit $failed
