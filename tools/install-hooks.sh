#!/bin/sh
# Links tools/hooks' hooks into this clone's hooks directory (beside the ones
# there, such as Git LFS's)
root=$(git rev-parse --show-toplevel) || exit 1
hooks=$(git rev-parse --path-format=absolute --git-path hooks) || exit 1
mkdir -p "$hooks"
for hook in "$root"/tools/hooks/*; do
    name=$(basename "$hook")
    if [ -e "$hooks/$name" ] && [ ! -L "$hooks/$name" ]; then
        echo "install-hooks: $hooks/$name exists and isn't ours: left as it is" >&2
        continue
    fi
    ln -sf "$hook" "$hooks/$name"
    echo "install-hooks: $name"
done
