# Mullion starts zsh with this folder as $ZDOTDIR. This puts yours back at once, so zsh reads all
# of your own files, and then adds the shell integration.

if [[ -n "${MULLION_ZDOTDIR+x}" ]]; then
    'builtin' 'export' ZDOTDIR="$MULLION_ZDOTDIR"
    'builtin' 'unset' MULLION_ZDOTDIR
else
    'builtin' 'unset' ZDOTDIR
fi
'builtin' 'unset' MULLION_SHELL_INTEGRATION

if [[ -o interactive ]]; then
    'builtin' 'source' "${${(%):-%x}:A:h:h}/mullion.zsh"
fi
[[ ! -r "${ZDOTDIR-$HOME}/.zshenv" ]] || 'builtin' 'source' "${ZDOTDIR-$HOME}/.zshenv"
