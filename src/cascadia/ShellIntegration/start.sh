# Starts your login shell in a WSL distribution, with Mullion's shell integration for it.
# Nothing in the distribution is changed. A shell that isn't known here starts as it always does.

d=$MULLION_SHELL_INTEGRATION
s=$SHELL
[ -x "$s" ] || s=$(getent passwd "$(id -u)" 2>/dev/null | cut -d: -f7)
[ -x "$s" ] || s=/bin/sh

case ${s##*/} in
bash)
    # In this mode bash reads no file but $ENV, which then reads all the others.
    [ -z "${ENV+x}" ] || export MULLION_ENV="$ENV"
    export ENV="$d/mullion.bash"
    exec "$s" --posix -l
    ;;
zsh)
    [ -z "${ZDOTDIR+x}" ] || export MULLION_ZDOTDIR="$ZDOTDIR"
    export ZDOTDIR="$d/zsh"
    exec "$s" -l
    ;;
fish)
    exec "$s" -l -C 'source $MULLION_SHELL_INTEGRATION/mullion.fish'
    ;;
esac
unset MULLION_SHELL_INTEGRATION
exec "$s" -l
