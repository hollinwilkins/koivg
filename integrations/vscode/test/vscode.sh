#!/bin/sh
# The extension's test in VS Code (a window of its own, closed after): a
# copy of examples/apps/kanban in a temporary folder. VS Code: $VSCODE, else
# macOS's app's. The extension: $EXTENSION (a folder: a .vsix unpacked), else
# this one.
here="$(cd "$(dirname "$0")/.." && pwd)"
root="$here/../.."
work="$(cd "$(mktemp -d)" && pwd -P)"
cp "$root/examples/apps/kanban.jsx" "$root/examples/apps/kanban.json" "$root/examples/apps/team.jsx" "$root/examples/apps/team-card.jsx" "$work/"
cp "$root/examples/apps/hud.kui.jsx" "$root/examples/apps/hud.host.json" "$work/"
vscode="${VSCODE:-/Applications/Visual Studio Code.app/Contents/MacOS/Code}"
# (Chromium's: frames for a window behind others, the preview's
# requestAnimationFrame, which kuiapp's loop waits on)
"$vscode" --disable-renderer-backgrounding --disable-backgrounding-occluded-windows --disable-background-timer-throttling --new-window --disable-extensions --disable-workspace-trust --skip-welcome --skip-release-notes \
  --user-data-dir "$work/.user" --extensions-dir "$work/.extensions" \
  --extensionDevelopmentPath="${EXTENSION:-$here}" --extensionTestsPath="$here/test/vscode/index.js" "$work"
status=$?
rm -rf "$work"
exit $status
