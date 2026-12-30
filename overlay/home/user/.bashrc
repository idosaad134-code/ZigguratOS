case $- in *i*) ;; *) return ;; esac
export EDITOR=micro VISUAL=micro PAGER=less LESS=-R
export LS_COLORS='di=31:ex=32:ln=36:*.txt=32:*.md=32:*.zip=35:*.tar=35:*.gz=35:*.mp3=95:*.mp4=95:*.png=36:*.jpg=36'
export GREP_COLORS='mt=31'
HISTCONTROL=ignoreboth HISTSIZE=5000
shopt -s histappend checkwinsize autocd
alias ls='ls --color=auto' ll='ls -la' grep='grep --color=auto' cls=clear
help() { if [ $# = 0 ]; then ziggurat-help; else builtin help "$@"; fi; }
_place() { local p=$PWD; [[ $p == "$HOME"* ]] && p=/Home${p#"$HOME"}; ZIG_AT=C:$p; }
PROMPT_COMMAND=_place
PS1='\[\e[34m\]${ZIG_AT}>\[\e[30m\]'
PS0='\e[0m'
[ -f /usr/share/bash-completion/bash_completion ] && . /usr/share/bash-completion/bash_completion
if [ -n "$ZIG_BANNER" ]; then unset ZIG_BANNER; ziggurat-banner; fi
