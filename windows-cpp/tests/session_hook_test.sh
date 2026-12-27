#!/usr/bin/env bash
# Which command lines start a new session.  Run: bash session_hook_test.sh
hook=$(cd "$(dirname "$0")/../assets" && pwd)/session-hook.sh
fail=0
check() {   # check clear|inline "command line"
    local out got=inline
    out=$(LINES=5 bash --norc --noprofile -c '
        set -o history; history -s "$2"; . "$1"' _ "$hook" "$2")
    [[ $out == *$'\e[H'* ]] && got=clear
    [[ $got == "$1" ]] || { echo "FAIL: '$2' expected $1, got $got"; fail=1; }
}
for c in claude "claude --resume" codex "cd ~/x && claude" "FOO=1 codex" \
         "ssh host" "ssh -p 22 -i key user@host" python3 node \
         "psql -h db -U me" "sqlite3 file.db"; do
    check clear "$c"
done
for c in ls "sudo -i" su "sudo claude" "claude --version" "claude -p hi" \
         "codex exec x" "claude mcp list" ssh "ssh host uptime" "ssh -V" \
         "ssh -N -L 1:a:2 host" "python3 x.py" "claude | tee log" \
         "psql -c 'select 1'" "sqlite3 file.db 'select 1'" "echo claude"; do
    check inline "$c"
done
((fail)) || echo "all passed"
exit $fail
