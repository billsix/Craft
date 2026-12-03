#!/usr/bin/env bash
# What `make shell` / `make shell-exec` run: cd to the repo and exec bash
# (interactive with no args; runs the shell-exec payload otherwise).
set -e
cd /craft

# clangd reads builddir/compile_commands.json (named by the repo's .clangd).
# Meson records absolute paths, so a build dir configured outside this
# container (another mount path) gives clangd paths that do not exist here.
# Configure one for this mount when it is missing, was set up elsewhere, or
# has no database; configuring writes compile_commands.json without compiling.
build_source=$(sed -n 's/.*"source": *"\([^"]*\)".*/\1/p' \
    builddir/meson-info/meson-info.json 2>/dev/null || true)
if [ "$build_source" != "/craft" ] ||
    [ ! -f builddir/compile_commands.json ]; then
    if [ -n "$build_source" ] && [ "$build_source" != "/craft" ]; then
        echo "shell.sh: builddir was configured for $build_source;" \
            "reconfiguring it for /craft" >&2
        rm -rf builddir
    fi
    meson setup builddir --prefix=/usr/local >/dev/null ||
        echo "shell.sh: configuring builddir failed; clangd has no compile database" >&2
fi
exec bash "$@"
