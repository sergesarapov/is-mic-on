# is-mic-on

An OBS Studio plugin for macOS. It adds a **Mic Status** window with a large microphone badge, so you can tell at a glance whether your mic is live:

- 🟢 **green**: the microphone is live
- 🔴 **red with a slash**: the microphone is muted
- ⚪ **grey**: no audio source is selected

Click the badge to mute or unmute. The badge updates right away when you mute from the OBS mixer, a hotkey or anywhere else.

## Requirements

- OBS Studio 33 or later
- macOS 13 or later

## Install

### Option 1: download the prebuilt plugin (Intel Macs)

The prebuilt plugin is for the **Intel (x86_64)** build of OBS. If you use the Apple Silicon build of OBS, see [Option 2](#option-2-build-from-source).

1. Download `is-mic-on-<version>-macos-x86_64.zip` from the [Releases page](https://github.com/sergesarapov/is-mic-on/releases/latest) and unzip it. You get a folder that contains `is-mic-on.plugin`, `Install.command` and `Uninstall.command`.
2. Double-click **`Install.command`**. A Terminal window opens. The installer removes the macOS download quarantine flag from the plugin and copies it to `~/Library/Application Support/obs-studio/plugins/`.
3. Restart OBS.

**If macOS says it can't open `Install.command`:** the installer isn't signed by an identified developer, so macOS blocks it the first time. `Uninstall.command` gets the same treatment.
- On macOS 15 or later: click **Done**, open **System Settings → Privacy & Security**, scroll down and click **Open Anyway** next to the script, then confirm.
- On macOS 13 or 14: right-click the script, choose **Open**, then click **Open** again.

<details>
<summary>Manual install (what the installer does)</summary>

Run these commands from the unzipped folder:

```sh
# The plugin isn't notarized by Apple, so remove the download quarantine flag.
# Otherwise macOS may block OBS from loading it.
xattr -dr com.apple.quarantine is-mic-on.plugin

# Copy it into OBS's user plugin folder.
mkdir -p ~/Library/Application\ Support/obs-studio/plugins
cp -R is-mic-on.plugin ~/Library/Application\ Support/obs-studio/plugins/
```

Then restart OBS.
</details>

### Option 2: build from source

This option works on both Intel and Apple Silicon. It needs only the Xcode Command Line Tools (`xcode-select --install`). You don't need full Xcode or CMake.

```sh
git clone https://github.com/sergesarapov/is-mic-on.git
cd is-mic-on
make install
```

Restart OBS afterwards. The first `make` downloads the headers it needs into `deps/`, which takes about 30 MB.

## Usage

- The first time OBS starts with the plugin, **Mic Status** opens as its own floating window. You can drag it anywhere, resize it, or dock it into the main OBS window. If you close it, reopen it from **Docks → Mic Status**.
- Use the drop-down under the badge to choose which audio source to watch. If you haven't chosen one, the plugin uses your first macOS audio input (normally **Mic/Aux**). It remembers your choice.

## Uninstall

Uninstalling removes the plugin and its saved settings. The Mic Status window disappears from OBS the next time OBS starts. Use any of these:

- **With the uninstaller:** double-click `Uninstall.command` in the folder you downloaded. If you no longer have that folder, download the zip from the [Releases page](https://github.com/sergesarapov/is-mic-on/releases/latest) again.
- **From the source folder:** run `make uninstall`.
- **By hand:** quit OBS and delete these two folders (in Finder, press **⇧⌘G** and paste the path):
  ```sh
  rm -rf ~/Library/Application\ Support/obs-studio/plugins/is-mic-on.plugin
  rm -rf ~/Library/Application\ Support/obs-studio/plugin_config/is-mic-on
  ```

Then restart OBS if it was running.

## Troubleshooting

If the Mic Status window doesn't appear:

1. Check **Docks → Mic Status** in OBS.
2. Open **Help → Log Files → View Current Log** and search for `is-mic-on`. A line reading `[is-mic-on] loaded` means the plugin loaded.
3. If there's no such line, make sure the plugin's architecture matches your OBS: Intel builds need the x86_64 plugin, and Apple Silicon builds need you to build from source. If you installed it manually, also check that you removed the quarantine flag.

## How the build works

- The plugin links against the libraries inside your installed `/Applications/OBS.app` (libobs, the frontend API and Qt).
- Headers come from:
  - obs-studio at tag `OBS_TAG` (sparse clone)
  - OBS's official prebuilt Qt package `QT_DEPS`, checked against its SHA-256
  - [SIMDe](https://github.com/simd-everywhere/simde)
- To build for a different OBS version, update `OBS_TAG`, `QT_DEPS` and `QT_SHA256` in the `Makefile`. The values are in `CMakePresets.json` in obs-studio at that tag. Then run `make distclean && make install`.
- `make dist` builds the release zip: the plugin plus `Install.command` and `Uninstall.command`.
- Some Command Line Tools installs keep a stale, partial `usr/include/c++/v1` folder that breaks C++ builds. The Makefile works around this by using the macOS SDK's libc++ headers directly.

## License

[GPL-2.0-or-later](LICENSE), the same license as OBS Studio.
