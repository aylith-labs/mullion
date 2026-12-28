# Shell integration for zsh. See zsh/.zshenv for how it gets here.
#
# It tells the terminal where each prompt, command and output begins (OSC 133), how the command
# ended, and which folder the shell is in (OSC 7). A shell that does so itself is left alone.

__mullion_folder() {
    emulate -L zsh
    [[ $PWD != $__mullion_pwd ]] || return 0
    typeset -g __mullion_pwd=$PWD
    local p=$PWD
    [[ $p != *[[:cntrl:]]* ]] || return 0
    p=${p//\%/%25}
    p=${p//\#/%23}
    p=${p//\?/%3F}
    if [[ $p == /mnt/[a-z] || $p == /mnt/[a-z]/* ]]; then
        p=/${p[6]}:${${p[7,-1]}:-/}
    elif [[ -n $WSL_DISTRO_NAME ]]; then
        p=wsl.localhost/$WSL_DISTRO_NAME$p
    else
        return 0
    fi
    builtin printf '\e]7;file://%s\a' "$p"
}

__mullion_before() {
    local code=$?
    if [[ -n $__mullion_ran ]]; then
        builtin printf '\e]133;D;%s\a' "$code"
    elif [[ -n $__mullion_shown ]]; then
        # An empty line, or Ctrl+C.
        builtin printf '\e]133;D\a'
    fi
    typeset -g __mullion_ran= __mullion_shown=1
    __mullion_folder
    return $code
}

# After everything else, because some prompts write PS1 anew each time.
__mullion_after() {
    [[ $PS1 == *']133;B'* ]] || PS1=$'%{\e]133;A\a%}'$PS1$'%{\e]133;B\a%}'
    if [[ $precmd_functions[-1] != __mullion_after ]]; then
        precmd_functions=(${precmd_functions:#__mullion_after} __mullion_after)
    fi
}

__mullion_preexec() {
    typeset -g __mullion_ran=1
    builtin printf '\e]133;C\a'
}

# The first prompt comes after all of your files, so this is when to look.
__mullion_first() {
    local code=$? name
    precmd_functions=(${precmd_functions:#__mullion_first})
    for name in ${(k)functions}; do
        if [[ $name != __mullion_* && $functions[$name] == *']133;'* ]]; then
            return $code
        fi
    done
    [[ $PS1 != *']133;'* ]] || return $code
    precmd_functions=(__mullion_before $precmd_functions __mullion_after)
    preexec_functions=($preexec_functions __mullion_preexec)
    # The list that zsh goes through now is still the old one.
    __mullion_before
    __mullion_after
    return $code
}

typeset -ga precmd_functions preexec_functions
precmd_functions+=(__mullion_first)
