# Shell integration for bash, in WSL and in Git for Windows. Mullion starts bash with --posix and
# this file as $ENV, so this first reads the files that bash would have read by itself.
#
# It tells the terminal where each prompt, command and output begins (OSC 133), how the command
# ended, and which folder the shell is in (OSC 7). A shell that does so itself is left alone.

set +o posix
shopt -u inherit_errexit 2>/dev/null
unset ENV MULLION_SHELL_INTEGRATION
if [ -n "${MULLION_ENV+x}" ]; then
    export ENV="$MULLION_ENV"
    unset MULLION_ENV
fi
[ "$HISTFILE" != "$HOME/.sh_history" ] || HISTFILE=$HOME/.bash_history

if shopt -q login_shell; then
    [ ! -r /etc/profile ] || . /etc/profile
    for __mullion_file in ~/.bash_profile ~/.bash_login ~/.profile; do
        if [ -r "$__mullion_file" ]; then
            . "$__mullion_file"
            break
        fi
    done
    unset __mullion_file
else
    [ ! -r /etc/bash.bashrc ] || . /etc/bash.bashrc
    [ ! -r ~/.bashrc ] || . ~/.bashrc
fi

if [[ $- == *i* && "$PS0$PS1${PROMPT_COMMAND[*]}$(declare -f)" != *']133;'* ]]; then
    __mullion_folder() {
        [[ $PWD != "$__mullion_pwd" ]] || return 0
        __mullion_pwd=$PWD
        local p=$PWD
        case $p in
        *[[:cntrl:]]*) return 0 ;;
        esac
        p=${p//'%'/%25}
        p=${p//'#'/%23}
        p=${p//'?'/%3F}
        if [[ -n $WSL_DISTRO_NAME ]]; then
            if [[ $p =~ ^/mnt/([a-z])(/.*)?$ ]]; then
                p=/${BASH_REMATCH[1]}:${BASH_REMATCH[2]:-/}
            else
                p=wsl.localhost/$WSL_DISTRO_NAME$p
                printf '\e]7;file://%s\a' "$p"
                return 0
            fi
        elif [[ $p =~ ^/([a-z])(/.*)?$ ]]; then
            p=/${BASH_REMATCH[1]}:${BASH_REMATCH[2]:-/}
        else
            p=/$(pwd -W 2>/dev/null) || return 0
        fi
        printf '\e]7;file://%s\a' "$p"
    }

    __mullion_before() {
        local code=$?
        if [[ -n $__mullion_ran ]]; then
            printf '\e]133;D;%s\a' "$code"
        elif [[ -n $__mullion_shown ]]; then
            # An empty line, or Ctrl+C.
            printf '\e]133;D\a'
        fi
        __mullion_ran=
        __mullion_shown=1
        __mullion_folder
        return "$code"
    }

    # After everything else, because some prompts write PS1 anew each time.
    __mullion_after() {
        [[ $PS1 == *']133;B'* ]] || PS1='\[\e]133;A\a\]'$PS1'\[\e]133;B\a\]'
    }

    if ((BASH_VERSINFO[0] > 5 || (BASH_VERSINFO[0] == 5 && BASH_VERSINFO[1] >= 1))) && [[ $(declare -p PROMPT_COMMAND 2>/dev/null) == 'declare -a'* ]]; then
        PROMPT_COMMAND=(__mullion_before "${PROMPT_COMMAND[@]}" __mullion_after)
    else
        PROMPT_COMMAND=__mullion_before$'\n'$PROMPT_COMMAND$'\n'__mullion_after
    fi

    # Shown when a command starts. The expansion shows nothing; it remembers that one did.
    PS0='${PS1:$((__mullion_ran=1,0)):0}\e]133;C\a'$PS0
fi
