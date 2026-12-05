#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Removes the is-mic-on OBS plugin and its saved settings.
# Double-click it in Finder, or run it from Terminal.

set -euo pipefail

OBS_DIR="$HOME/Library/Application Support/obs-studio"
PLUGIN="$OBS_DIR/plugins/is-mic-on.plugin"
SETTINGS="$OBS_DIR/plugin_config/is-mic-on"

echo "== is-mic-on uninstaller =="
echo

removed=0
for path in "$PLUGIN" "$SETTINGS"; do
	if [[ -e "$path" ]]; then
		rm -rf "$path"
		echo "Removed: $path"
		removed=1
	fi
done

echo
if [[ $removed -eq 0 ]]; then
	echo "is-mic-on was not installed. Nothing to do."
else
	echo "Done! is-mic-on is uninstalled."
	if pgrep -x OBS >/dev/null 2>&1; then
		echo "OBS is running: quit and reopen it to finish."
	fi
fi
echo
echo "You can close this window."
