# Star Term session hook. Bash sources this from PS0, after a command is entered
# and before it runs. When the command starts a new interactive session, the
# window is scrolled into history so the program's banner starts at the top.
# Everything goes through the terminal, so ConPTY stays in step with the screen.
# It runs in a command substitution: nothing here leaks into the user's shell.

__st_new_session() {
    local line cmd arg i
    local -a words args

    line=$(HISTTIMEFORMAT= builtin history 1) || return 1
    [[ $line =~ ^[[:space:]]*[0-9]+\*?[[:space:]]+(.*)$ ]] || return 1
    line=${BASH_REMATCH[1]}

    # Multi-line, piped, redirected and background commands stay inline.
    case $line in *$'\n'*|*'|'*|*'>'*|*'<'*|*'&') return 1 ;; esac
    line=${line##*&&}
    line=${line##*;}
    read -ra words <<<"$line"

    i=0
    while [[ ${words[i]-} =~ ^([A-Za-z_][A-Za-z0-9_]*=.*|time|nohup|command|exec|env)$ ]]; do
        i=$((i + 1))
    done
    cmd=${words[i]-}
    cmd=${cmd##*/}
    args=("${words[@]:i+1}")

    # sudo and su are deliberately not listed: they continue the current session.
    case $cmd in
        claude|codex|gemini|aider|opencode|copilot)
            for arg in "${args[@]}"; do
                case $arg in
                    -v|-V|--version|-h|--help|-p|--print) return 1 ;;
                esac
            done
            case ${args[0]-} in
                exec|e|mcp|doctor|update|upgrade|config|install|plugin|login|logout|completion|help)
                    return 1 ;;
            esac
            ;;
        ssh)
            # Only an interactive login: a host and no remote command.
            for ((i = 0; i < ${#args[@]}; i++)); do
                case ${args[i]} in
                    -*[NfVGQO]*) return 1 ;;
                    -[bcDEeFIiJLlmopRSWw]) i=$((i + 1)) ;;
                    -*) ;;
                    *) break ;;
                esac
            done
            ((i == ${#args[@]} - 1)) || return 1
            ;;
        python|python3|ipython|node|irb)
            ((${#args[@]} == 0)) || return 1
            ;;
        psql|mysql|mariadb|sqlite3)
            for arg in "${args[@]}"; do
                case $arg in
                    -c*|-e*|-f*|-l|-V|--version|--help|--command*|--execute*|--file*|--list)
                        return 1 ;;
                esac
            done
            # sqlite3 takes SQL as a second plain argument.
            [[ $cmd != sqlite3 ]] || ((${#args[@]} <= 1)) || return 1
            ;;
        *) return 1 ;;
    esac
}

if __st_new_session; then
    __st_rows=${LINES:-}
    [[ $__st_rows ]] || read -r __st_rows _ < <(stty size </dev/tty 2>/dev/null)
    # The cursor is below the command line, so rows - 1 newlines scroll exactly
    # the used lines into history without adding blank ones.
    for ((__st_n = 1; __st_n < ${__st_rows:-24}; __st_n++)); do printf '\n'; done
    printf '\033[H\033[J'
fi
