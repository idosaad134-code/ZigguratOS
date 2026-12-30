#!/bin/bash
# Runs a command in the isolated build folder:   ./run.sh <command...>
# With --host in front it runs as root right outside that folder instead.
# On Windows (Git Bash) this goes through WSL's Ubuntu, on Linux through sudo.
here=$(dirname "$(realpath "$0")")
via=(bash build/in-tools.sh)
[ "$1" = --host ] && { via=(); shift; }
if command -v wsl.exe >/dev/null && command -v cygpath >/dev/null; then
    export MSYS_NO_PATHCONV=1 WSL_UTF8=1
    exec wsl.exe -d "${WSL_DISTRO:-Ubuntu}" -u root --cd "$(cygpath -w "$here")" -- env ZIGGURAT_BUILD="$ZIGGURAT_BUILD" "${via[@]}" "$@"
fi
cd "$here" && exec sudo env ZIGGURAT_BUILD="$ZIGGURAT_BUILD" "${via[@]}" "$@"
