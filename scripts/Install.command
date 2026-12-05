#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Installs the is-mic-on.plugin that sits next to this script into OBS's
# user plugin folder. Double-click it in Finder, or run it from Terminal.

set -euo pipefail

PLUGIN="is-mic-on.plugin"
DEST="$HOME/Library/Application Support/obs-studio/plugins"
OBS_APP="${OBS_APP:-/Applications/OBS.app}"

cd "$(dirname "$0")"

echo "== is-mic-on installer =="
echo

if [[ ! -d "$PLUGIN" ]]; then
	echo "Error: $PLUGIN was not found next to this installer."
	echo "Unzip the whole download and run Install.command from that folder."
	exit 1
fi

# Uses only tools that ship with macOS. Avoid lipo/otool etc.: they are
# Command Line Tools stubs and would prompt to install the developer tools.
archs_of() {
	/usr/bin/file -b "$1" 2>/dev/null | grep -oE 'x86_64|arm64e?' | sort -u | tr '\n' ' ' | sed 's/ $//' || true
}

# Warn if the plugin's architecture doesn't match the installed OBS.
if [[ -x "$OBS_APP/Contents/MacOS/OBS" ]]; then
	plugin_archs=$(archs_of "$PLUGIN/Contents/MacOS/is-mic-on")
	obs_archs=$(archs_of "$OBS_APP/Contents/MacOS/OBS")
	match=0
	for a in $obs_archs; do
		[[ " $plugin_archs " == *" $a "* ]] && match=1
	done
	if [[ $match -eq 0 && -n "$obs_archs" ]]; then
		echo "Warning: this plugin is built for '$plugin_archs' but your OBS is '$obs_archs'."
		echo "OBS will not load it. Build from source instead (see the README)."
		echo
	fi
fi

echo "1/2  Removing the macOS download quarantine flag..."
xattr -dr com.apple.quarantine "$PLUGIN" 2>/dev/null || true

echo "2/2  Copying the plugin to:"
echo "     $DEST"
mkdir -p "$DEST"
rm -rf "$DEST/$PLUGIN"
cp -R "$PLUGIN" "$DEST/"
xattr -dr com.apple.quarantine "$DEST/$PLUGIN" 2>/dev/null || true

echo
echo "Done! is-mic-on is installed."
if pgrep -x OBS >/dev/null 2>&1; then
	echo "OBS is running: quit and reopen it to load the plugin."
else
	echo "Start OBS. The Mic Status window opens on first launch."
fi
echo
echo "You can close this window."
