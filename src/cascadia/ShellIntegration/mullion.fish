# Shell integration for fish. Mullion has fish read this after your own files.
#
# It tells the terminal where each prompt, command and output begins (OSC 133), how the command
# ended, and which folder the shell is in (OSC 7). From version 4 on fish has the marks itself.

set -e MULLION_SHELL_INTEGRATION

function __mullion_folder --on-event fish_prompt
    set -l p (string replace -a '%' '%25' -- $PWD | string replace -a '#' '%23' | string replace -a '?' '%3F')
    if string match -qr '^/mnt/[a-z](/|$)' -- $p
        set p (string replace -r '^/mnt/([a-z])/?' '/$1:/' -- $p)
    else if set -q WSL_DISTRO_NAME
        set p wsl.localhost/$WSL_DISTRO_NAME$p
    else
        return
    end
    printf '\e]7;file://%s\a' $p
end

if string match -qr '^[0-3]\.' -- $version; and not functions fish_prompt | string match -q '*]133;*'
    function __mullion_before --on-event fish_prompt
        printf '\e]133;A\a'
    end
    function __mullion_run --on-event fish_preexec
        printf '\e]133;C\a'
    end
    function __mullion_done --on-event fish_postexec
        printf '\e]133;D;%s\a' $status
    end
    functions -c fish_prompt __mullion_fish_prompt
    function fish_prompt
        __mullion_fish_prompt
        printf '\e]133;B\a'
    end
end
