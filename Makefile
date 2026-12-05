# Builds the is-mic-on OBS plugin with only the Xcode Command Line Tools.
# Headers come from OBS's own sources / prebuilt Qt; we link against the
# libraries shipped inside the installed OBS.app.

PLUGIN    := is-mic-on
OBS_APP   ?= /Applications/OBS.app
ARCH      ?= $(shell uname -m)

# Must match the installed OBS (see CMakePresets.json in obs-studio at that tag).
OBS_TAG   ?= 33.0.3
QT_DEPS   ?= 2026-10-23
QT_SHA256 ?= b216560cea8497207f9fc350c713716fb84aec6b973bb0ff8ac6add7734abad5

DEPS      := deps
OBS_SRC   := $(DEPS)/obs-studio
QT_DIR    := $(DEPS)/qt6
SIMDE_DIR := $(DEPS)/simde
SIMDE_TAG ?= v0.8.2
BUILD     := build
BUNDLE    := $(BUILD)/$(PLUGIN).plugin
BIN       := $(BUNDLE)/Contents/MacOS/$(PLUGIN)
OBJ       := $(BUILD)/$(PLUGIN).o
INSTALL_DIR := $(HOME)/Library/Application Support/obs-studio/plugins

OBS_FW    := $(OBS_APP)/Contents/Frameworks
SDK       ?= $(shell xcrun --show-sdk-path)

# Use the SDK's libc++ headers explicitly: some Command Line Tools installs keep
# a stale, partial usr/include/c++/v1 that shadows them.
CXXFLAGS  := -std=c++17 -O2 -fPIC -fvisibility=hidden -arch $(ARCH) -mmacosx-version-min=13.0 \
             -isysroot $(SDK) -nostdinc++ -isystem $(SDK)/usr/include/c++/v1 \
             -Wall -Wextra -Wno-unused-parameter \
             -Iinclude -I$(OBS_SRC)/libobs -I$(OBS_SRC)/frontend/api -isystem $(SIMDE_DIR) -iframework $(QT_DIR)/lib
LDFLAGS   := -bundle -arch $(ARCH) -mmacosx-version-min=13.0 \
             -F$(OBS_FW) -framework libobs -framework QtWidgets -framework QtGui -framework QtCore \
             $(OBS_FW)/obs-frontend-api.dylib \
             -Wl,-rpath,@executable_path/../Frameworks

OBS_HDR   := $(OBS_SRC)/libobs/obs.h
QT_HDR    := $(QT_DIR)/lib/QtCore.framework/Headers/QtCore
SIMDE_HDR := $(SIMDE_DIR)/simde/x86/sse2.h

.PHONY: all deps install uninstall clean distclean

all: $(BIN)

deps: $(OBS_HDR) $(QT_HDR) $(SIMDE_HDR)

$(SIMDE_HDR):
	git clone --depth 1 --branch $(SIMDE_TAG) https://github.com/simd-everywhere/simde.git $(SIMDE_DIR)

$(OBS_HDR):
	git clone --depth 1 --branch $(OBS_TAG) --filter=blob:none --sparse \
		https://github.com/obsproject/obs-studio.git $(OBS_SRC)
	cd $(OBS_SRC) && git sparse-checkout set libobs frontend/api

$(QT_HDR):
	mkdir -p $(QT_DIR)
	curl -fL -o $(DEPS)/qt6.tar.xz \
		https://github.com/obsproject/obs-deps/releases/download/$(QT_DEPS)/macos-deps-qt6-$(QT_DEPS)-universal.tar.xz
	echo "$(QT_SHA256)  $(DEPS)/qt6.tar.xz" | shasum -a 256 -c
	tar -xJf $(DEPS)/qt6.tar.xz -C $(QT_DIR)
	rm $(DEPS)/qt6.tar.xz

$(OBJ): src/$(PLUGIN).cpp | $(OBS_HDR) $(QT_HDR) $(SIMDE_HDR)
	@mkdir -p $(BUILD)
	clang++ $(CXXFLAGS) -c $< -o $@

$(BIN): $(OBJ) bundle/Info.plist
	@mkdir -p $(BUNDLE)/Contents/MacOS $(BUNDLE)/Contents/Resources
	cp bundle/Info.plist $(BUNDLE)/Contents/Info.plist
	clang++ $(OBJ) $(LDFLAGS) -o $@
	codesign --force --sign - $(BUNDLE)

install: $(BIN)
	mkdir -p "$(INSTALL_DIR)"
	rm -rf "$(INSTALL_DIR)/$(PLUGIN).plugin"
	cp -R $(BUNDLE) "$(INSTALL_DIR)/"
	@echo "Installed to $(INSTALL_DIR)/$(PLUGIN).plugin - restart OBS."

uninstall:
	rm -rf "$(INSTALL_DIR)/$(PLUGIN).plugin"
	rm -rf "$(HOME)/Library/Application Support/obs-studio/plugin_config/$(PLUGIN)"

clean:
	rm -rf $(BUILD)

distclean: clean
	rm -rf $(DEPS)

VERSION   := $(shell /usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' bundle/Info.plist)
DIST_NAME := $(PLUGIN)-$(VERSION)-macos-$(ARCH)
DIST      := $(BUILD)/$(DIST_NAME).zip
STAGE     := $(BUILD)/stage/$(DIST_NAME)

# Zip layout: <DIST_NAME>/{is-mic-on.plugin, Install.command, Uninstall.command}
.PHONY: dist
dist: $(BIN) scripts/Install.command scripts/Uninstall.command
	rm -rf $(BUILD)/stage $(DIST)
	mkdir -p $(STAGE)
	cp -R $(BUNDLE) $(STAGE)/
	cp scripts/Install.command scripts/Uninstall.command $(STAGE)/
	chmod +x $(STAGE)/Install.command $(STAGE)/Uninstall.command
	ditto -c -k --keepParent $(STAGE) $(DIST)
	@echo "Created $(DIST)"
