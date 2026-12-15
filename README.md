# Surge XT Android (and iOS) Port

This repository is a fork of [vicwomg/surge-ios-android](https://github.com/vicwomg/surge-ios-android) rebased onto current upstream Surge XT.

The Android app is the **complete Surge XT codebase wrapped in an APK as-is**: the full C++/JUCE synthesizer engine and the complete Surge XT user interface (all oscillators, filters, modulators, effects, wavetables, patch browser, editors and settings) are compiled natively for `arm64-v8a` with the NDK and bundled with the factory patches, wavetables, skins and other factory content from `resources/data`. It is not a remake, a reimplementation, or a subset of the synth; the APK ships the real `libsurge-xt_Standalone.so` built from the upstream Surge XT sources in this repository.

Since Surge XT is built on JUCE, it has very good compatibility with mobile platforms and required a few tweaks to get it working properly on touch screens.

**Please note** I am not affiliated with the Surge Synth Team in any way. Surge XT's GPLv3 licensing prohibits distribution in any kind of App Store or Google Play Store.

## Android

- **Full editor opens by default.** The app runs the complete Surge XT editor (all oscillators, filters, modulators, effects, wavetable/Lua editors, patch browser and settings), built natively for `arm64-v8a`.
- **Docked on-screen piano.** A large multi-touch piano sits below the full editor (open by default, toggle with **keys**): independent fingers, glissando drags, velocity from touch height, pitch-bend and mod wheels, octave shift and sustain hold. No MIDI keyboard is required.
- **Optional Perform view.** Tap **perform** for a simplified full-screen view with a patch browser, macros, envelopes, filter, FX toggles, voice limit and the same on-screen piano. Tap the exit button to return to the full editor.
- **Touch controls for the full editor.** Two-finger pan, `+` / `-` / `fit` zoom buttons and long-press context menus (~0.75 s). Audio and MIDI settings are under **Options**. The screen stays on while the app is open.
- **Factory content bundled in the APK.** On first launch, and whenever the bundled content changes, the app extracts `resources/data` into private app storage. This takes a while on first launch; let it finish before playing.
- **No special permissions.** The app does not request microphone, storage or MIDI permissions.
- **Android builds use PUC-Rio Lua 5.2** instead of LuaJIT, because LuaJIT has no Android build.

### Requirements

- Android 10 (API 29) or newer on an `arm64-v8a` (64-bit ARM) device. There is no 32-bit, x86 or x86_64 APK.
- About 1.5 GB free space for the installed APK and first-launch factory data extraction.
- The APK is a standalone app; it does not provide VST3/CLAP/AU plugins.

### Install and upgrade

1. Download `SurgeXT-Android-<version>-arm64-v8a.apk` from [Releases](https://github.com/shahroodazerov-stack/surge-android/releases) (or build it yourself, see [Building for Android](#building-for-android)).
2. Allow "install unknown apps" for your browser or file manager when prompted.
3. Open the APK and install it. Android only accepts an update when the installed and new APK use the same signing key. The default release APK is debug-signed, and debug keys can differ between builds. If Android reports a signature mismatch, uninstall the old build first; uninstalling deletes app storage, so copy user patches elsewhere first. Build and sign releases with the same keystore for future in-place upgrades.
4. On first launch, keep the app open while it extracts the bundled factory content.

### Android storage

- **Factory content** is extracted to app-private storage under `SurgeXTData` (normally `/data/user/0/com.shahroodazerov.surgext/files/SurgeXTData`). It is managed by the app and refreshed when the bundled content changes.
- **User patches, favorites, settings and saved audio setup** live in app-specific external storage, normally `/storage/emulated/0/Android/data/com.shahroodazerov.surgext/files/Surge XT`. This folder is removed if you uninstall the app, so copy patches elsewhere before uninstalling. User data from older internal-storage layouts is migrated automatically on launch.
- No broad storage permission is needed for either location.

### Verification

Each release asset includes a matching `.apk.sha256` file. To inspect a locally built or downloaded APK (ABI, native library, bundled assets, 16 KB page alignment, signature, package/version, size and SHA-256), run:

```bash
./scripts/verify_android_apk.sh path/to/SurgeXT-Android-2.0-arm64-v8a.apk
```

The script uses `zipalign` and `apksigner` from the Android SDK build-tools when `ANDROID_HOME` is set or the tools are on `PATH`.

### Known limits

- The full editor is a dense desktop-sized interface. On phones, expect to use the docked piano, zoom/pan and Perform view; the complete UI needs scrolling on small screens.
- Audio performance depends on the device. If audio crackles, lower **Voices** in the MISC panel and/or increase the audio buffer size in **Options**.
- The release build is signed with the debug keystore for sideloading and testing unless you configure your own signing key with the `SURGE_RELEASE_*` variables. Use the same keystore for every release you want to install as an in-place upgrade; never commit keystores or passwords. Surge XT is GPLv3 and is not distributed through Google Play.
- First-launch extraction writes all bundled factory data before the app is ready. This is normally a one-time delay; later launches reuse the extracted copy.

For devs:
**iOS Build Instructions:** Xcode build instructions are included in the original documentation below. The `.ipa` file can be generated with `create_ipa_build.sh`.
**Android Build Instructions:** See [Building for Android](#building-for-android) and [doc/ANDROID.md](doc/ANDROID.md). Prebuilt APKs are attached to the [Releases](https://github.com/shahroodazerov-stack/surge-android/releases) page when available, or built from the `android` branch. Pushing to `android` or a tag matching `android-v*` runs the [Android release APK](.github/workflows/android-release.yml) workflow, which publishes a GitHub Release with the APK and its `.sha256` (pushing `android` updates the `android-v<version>.0` release, for example `android-v2.0.0` for version 2.0).

Installation:

Go to the releases section of this repo: [Latest Release](https://github.com/shahroodazerov-stack/surge-android/releases/latest)

- iOS: installing the .ipa to a device requres signing it with a personal developer account, 3rd-party signing service, or sideloading methods (altstore, sidestore)
- Android: download the arm64 APK from the [Releases](https://github.com/shahroodazerov-stack/surge-android/releases) page and open it on the device to install. See [Install and upgrade](#install-and-upgrade) above.

# Surge XT

**If you are a musician looking to use Surge XT, please download the appropriate binary
[from our website](https://surge-synth-team.org/surge-xt/downloads/). Surge Synth Team makes regular releases for all supported
platforms.**

CI: [![CI Build Status](https://dev.azure.com/surge-synthesizer/surge/_apis/build/status/surge-synthesizer.surge?branchName=main)](https://dev.azure.com/surge-synthesizer/surge/_build/latest?definitionId=2&branchName=main)
Release: [![Release Build Status](https://dev.azure.com/surge-synthesizer/surge/_apis/build/status/surge-synthesizer.releases?branchName=master)](https://dev.azure.com/surge-synthesizer/surge/_build/latest?definitionId=1&branchName=master)
Release-XT: [![Release-XT Build Status](https://dev.azure.com/surge-synthesizer/surge/_apis/build/status/surge-synthesizer.releases-xt?branchName=master)](https://dev.azure.com/surge-synthesizer/surge/_build/latest?definitionId=13&branchName=master)

Surge XT is a free and open-source hybrid synthesizer, originally written and sold as a commercial product by @kurasu/Claes
Johanson at [Vember Audio](http://vemberaudio.se). In September 2018, Claes decided to release a partially completed
version of Surge 1.6 under GPL3, and a group of developers have been improving it since. You can learn more about the
team at https://surge-synth-team.org/ or connect with us
on [Discord](https://discord.gg/spGANHw)
.

If you would also like to participate in discussions, testing and design of Surge XT, we have details below.

This readme serves as the root of developer documentation for Surge XT.

# Developing Surge XT

We welcome developers! Our workflow revolves around GitHub issues in this repository and conversations at our Discord
server. You can read our developer guidelines
in [our developer guide document](doc/Developer%20Guide.md). If you want to contribute and are new to Git, we also have
a [Git How To](doc/How%20to%20Git.md), tailored at Surge XT development.

The developer guide also contains information about testing and debugging in particular hosts on particular platforms.

Surge XT uses CMake for all of its build-related tasks, and requires a set of free tools to build the synth. If you have
a development environment set up, you almost definitely have what you need, but if not, please check out:

- [Setting up Build Environment on Windows](#windows)
- [Setting up Build Environment on macOS](#macos)
- [Setting up Build Environment on Linux](#linux)

Once you have set your environment up, you need to checkout the Surge XT code with Git, grab submodules, run CMake to
configure, then run CMake to build. Your IDE may support CMake (more on that below), but a reliable way to build Surge XT
on all platforms is:

```
git clone https://github.com/surge-synthesizer/surge.git
cd surge
git submodule update --init --recursive
cmake -Bbuild -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target surge-staged-assets
```

(Replace `Release` with `Debug` or `RelWithDebInfo` consistently in both lines as you need.)

This will build all the Surge XT binary assets in the directory `build/surge_xt_products` and is often enough of a formula
to do a build.

> [!TIP]
> To only build the VST3, replace the above final command with this:

```bash
cmake --build build --config Release --target surge-xt_VST3
```

## Developing from your own fork

Our [Git How To](doc/How%20to%20Git.md) explains how we are using Git. If you want to develop from your own fork, please
consult there, but the short version is (1) fork this project on GitHub and (2) clone your fork, rather than the main
repo as described above. So press the `Fork` button here and then:

```
git clone git@github.com:youruserid/surge.git
```

and the rest of the steps are unchanged.

## Building projects for your IDE

When you run the first CMake step, CMake will generate IDE-compatible files for you. On Windows, it will generate Visual
Studio files. On Mac it will generate makefiles by default, but if you add the argument `-GXcode` you can get an XCode
project if you want.

Surge XT developers regularly develop with all sorts of tools. CLion, Visual Studio, vim, emacs, VS Code, and many others
can work properly with the software.

## Building a VST2

Due to licensing restrictions, VST2 builds of Surge XT **may not** be redistributed. However, it is possible to build a
VST2 of Surge XT for your own personal use. First, obtain a local copy of the VST2 SDK, and unzip it to a folder of your
choice. Then set `VST2SDK_DIR` to point to that folder:

```
export VST2SDK_DIR="/your/path/to/VST2SDK"
```

or, in the Windows command prompt:

```
set VST2SDK_DIR=c:\path\to\VST2SDK
```

Finally, run CMake afresh and build the VST2 targets:

```
cmake -Bbuild_vst2
cmake --build build_vst2 --config Release --target surge-xt_VST --parallel 4
cmake --build build_vst2 --config Release --target surge-fx_VST --parallel 4
```

You will then have VST2 plugins in `build_vst2/surge-xt_artefacts/Release/VST`
and `build_vst2/surge-fx_artefacts/Release/VST` respectively. Adjust the number of cores that will be used for building
process by modifying the value of `--parallel` argument.

## Building with support for ASIO

On Windows, building with ASIO is often preferred for Surge XT standalone, since it enables users to use the ASIO
low-latency audio driver.

We are grateful to Steinberg Media Technologies for updating their licensing to include GPL3 as an option,
which allows us to effortlessly provide ASIO support _out of the box_, without any special build procedures required.

## Building an LV2

Surge XT 1.3 family moves to JUCE 7, which includes support for LV2 builds. For a variety of reasons
we don't build LV2 either by default or in our CI pipeline. You can activate the LV2 build in your
environment by adding `-DSURGE_BUILD_LV2=TRUE` on your initial CMake build.

## Building and Using the Python Bindings

Surge XT uses `pybind` to expose the innards of the synth to Python code for direct
native access to all its features. This is a tool mostly useful for developers,
and the [surge-python](https://github.com/surge-synthesizer/surge-python)
repository shows some uses.

To use Surge XT in this manner, you need to build the Python extension. Here's
how (this shows the result on Mac, but Windows and Linux are similar).

First, configure a build with Python bindings activated:

```
cmake -Bignore/bpy -DSURGE_BUILD_PYTHON_BINDINGS=ON -DCMAKE_BUILD_TYPE=Release
```

Note the directory `ignore/bpy` could be anything you want. The `ignore`
directory is handy, since it is ignored via `.gitignore`.

Then build the Python plugin:

```
cmake --build ignore/bpy --parallel --target surgepy
```

which should result in the Python .dll being present:

```bash
% ls ignore/bpy/src/surge-python/*so
ignore/bpy/src/surge-python/surgepy.cpython-311-darwin.so
```

on Windows, look for the `.pyd` file instead:

```bash
ls ignore/bpy/src/surge-python/Debug/*pyd
```

and you should see a file like `surgepy.cp312-win_amd64.pyd`

Now you can finally start Python to load that. Here is an example interactive
session, but it will work similarly in the tool of your choosing:

```bash
% python3
Python 3.11.4 (main, Jun 20 2023, 17:37:48) [Clang 14.0.0 (clang-1400.0.29.202)] on darwin
Type "help", "copyright", "credits" or "license" for more information.
>>> import sys
>>> sys.path.append("ignore/bpy/src/surge-python")
>>> import surgepy
>>> surgepy.getVersion()
'1.3.main.850bd53b'
>>> quit()
```

on Windows, run `sys.path.append("ignore/bpy/src/surge-python/Debug")` instead, as the path is slightly different.

## Building an Installer

The CMake target `surge-xt-distribution` builds an install image on your platform at the end of the build process. On
Mac and Linux, the installer generator is built into the platform; on Windows, [Inno Setup](https://jrsoftware.org/isinfo.php)
and [7-Zip](https://7-zip.org/) should be on your PATH. The directory containing `7z.exe` (normally `C:\Program Files\7-Zip`)
and the directory containing `ISCC.exe` (normally `C:\Program Files (x86)\Inno Setup 6`) must be in your
PATH environment variable.

## Using CMake on the Command Line for More

We have a variety of other CMake options and targets which can allow you to develop and install Surge XT more easily.

### Plugin Development

JUCE supports a mode where a plugin (AU, VST3, etc...) is copied to a local install area after a build. This is off by
default with CMake, but you can turn it on with `-DSURGE_COPY_AFTER_BUILD=True` at `cmake` time.
If you do this on Unixes, building the VST3 or AU targets will copy them to the appropriate local area
(`~/.vst3` on Linux, `~/Library/Audio/Plugins` on Mac). On Windows it will attempt to install the VST3, so setting this
option may require administrator privileges in your build environment.

### CMake Install Targets (Linux and other non-Apple Unixes only)

On systems which are `UNIX AND NOT APPLE`, the CMake file provides an install target which will install all needed
assets to the `CMAKE_INSTALL_PREFIX`. This means a complete install can be accomplished by:

```
cmake -Bignore/sxt -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build ignore/sxt --config Release --parallel 8
sudo cmake --install ignore/sxt
```

and you should get a working install in `/usr/bin`, `/usr/share` and `/usr/lib`.

## Platform-specific Choices

### Building 32- vs 64-bit on Windows

If you are building with Visual Studio 2019, use the `-A` flag in your CMake command to specify 32/64-bit:

```bash
# 64-bit
cmake -Bbuild -G"Visual Studio 16 2019" -A x64

# 32-bit
cmake -Bbuild32 -G"Visual Studio 16 2019" -A Win32
```

If you are using an older version of Visual Studio, you must specify your preference with your choice of CMake generator:

```bash
# 64-bit
cmake -Bbuild -G"Visual Studio 15 2017 Win64"

# 32-bit
cmake -Bbuild32 -G"Visual Studio 15 2017"
```

### Building a Mac Fat Binary (ARM/Intel)

To build a fat binary on a Mac, simply add the following CMake argument to your initial CMake run:

```
-D"CMAKE_OSX_ARCHITECTURES=arm64;x86_64"
```

### Building for Android

Surge XT can be compiled as a standalone Android app from the checked-in Android Studio project in `android/`. Open that
directory as the Android Studio project, not the repository root. Detailed prerequisites, command-line builds,
troubleshooting and CI notes are in [doc/ANDROID.md](doc/ANDROID.md).

Host requirements:

- JDK 21 (for example Eclipse Temurin 21).
- Android SDK Platform 36, build-tools 36.0.0 and CMake 3.22.1.
- Android NDK `28.2.13676358`.
- `ANDROID_HOME` (or `ANDROID_SDK_ROOT`) pointing at the SDK.
- Git submodules initialized (`git submodule update --init --recursive`).
- Linux or macOS host. Windows hosts can use the same Gradle project with an Android SDK/NDK installation.

The NDK build compiles the full Surge XT engine and UI for `arm64-v8a` and can take a long time with LTO enabled.
Make sure the host has plenty of free disk space (the build tree plus the ~500 MB factory asset staging area).

To get started on a fresh clone:

1. Install Android Studio or the Android SDK command-line tools, then install SDK Platform 36, build-tools 36.0.0,
   CMake 3.22.1 and NDK `28.2.13676358` (for example with
   `sdkmanager "platforms;android-36" "build-tools;36.0.0" "ndk;28.2.13676358" "cmake;3.22.1"`).
2. Make sure Java 21 is available (`JAVA_HOME` or the Android Studio bundled JDK). The Gradle project also declares a
   Java 21 daemon toolchain.
3. Run `git submodule update --init --recursive` from the repository root.
4. Open `android/` in Android Studio and let Gradle sync, or build from the command line.

Build the release APK with the repository helper:

```bash
JAVA_HOME=/path/to/jdk-21 ANDROID_HOME=/path/to/android-sdk ./create_apk_build.sh
```

Or run Gradle directly:

```bash
cd android
./gradlew :app:assembleDebug
./gradlew :app:assembleRelease
```

On hosts where the JVM prints container cgroup warnings that confuse AGP's `jlink --version` probe, set
`JAVA_TOOL_OPTIONS="-Xlog:os+container=off"`. On memory-constrained hosts, pass a smaller Gradle heap such as
`-Dorg.gradle.jvmargs="-Xmx3g -Dfile.encoding=UTF-8"` and reduce `-Dorg.gradle.workers.max`.

The APKs are written to:

```text
android/app/build/outputs/apk/debug/app-debug.apk
android/app/build/outputs/apk/release/app-release.apk
```

Verify a built APK before installing or sharing it:

```bash
./scripts/verify_android_apk.sh android/app/build/outputs/apk/release/app-release.apk
```

The Android project builds the `surge-xt_Standalone` CMake target for `arm64-v8a` only. During the Gradle build,
`resources/data` is staged into generated Android assets and stamped with a content hash, so you do not need to copy
factory presets into `android/app/src/main/assets` by hand. On first launch, and whenever the asset stamp changes, the app
extracts the bundled Surge data into its private app files directory. Android builds use the vendored PUC-Rio Lua 5.2
backend (`-DSURGE_LUA_IMPL=puc`) because LuaJIT does not support Android.

The release build is configured for local testing and sideloading with the debug keystore. For distribution outside a
local device or emulator install, replace that with your own Android signing configuration. Never commit private keys or
keystore passwords to the repository.

GitHub Actions builds the release APK on `ubuntu-latest` for pushes to the `android` branch and tags matching
`android-v*` (see `.github/workflows/android-release.yml`). Tags publish the APK and `.apk.sha256` to a GitHub Release;
other runs upload the APK as a workflow artifact. The workflow installs JDK 21, Android SDK Platform 36, build-tools
36.0.0, NDK `28.2.13676358` and CMake 3.22.1, then runs the same verification script before uploading.

### Building for iOS

Surge XT can be compiled as a standalone iOS app. You will need Xcode and an Apple account.

To get started on a fresh clone:

1. Determine your Apple dev id by running `security find-identity -v -p codesigning` it will be listed after your email address in parenthesis.
2. Create your .env file: `cp .env.example .env`
3. Edit the .env file with the dev id from step 1.
4. Run `git submodule update --init --recursive`
5. Configure the project with CMake for iOS. `cmake -Bbuild_ios -GXcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DSURGE_SKIP_DISTRIBUTION=TRUE`
6. Open the generated project folder `build_ios` in Xcode
7. In the top bar, select the `surge-xt_Standalone` target, and choose an iOS Simulator or Device as the deployment target.
8. Click the `surge-xt_Standalone` target and click "Edit scheme", set the Build Configuration: "Release" (debug will work, but will be slow and garble the audio)
9. Build with the "play" button

By default, iOS builds bundle the factory data directory (`resources/data`) directly into the `.app` package. To make a slimmer build without bundled factory presets, configure with `-DSURGE_IOS_BUNDLE_FACTORY_DATA=OFF`:

```bash
cmake -Bbuild_ios -GXcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DSURGE_SKIP_DISTRIBUTION=TRUE -DSURGE_IOS_BUNDLE_FACTORY_DATA=OFF
```

Slim iOS builds still expose the app's Documents folder through iOS file sharing and the Files app. To add the factory data later, copy the contents of `resources/data` into a `Surge XT` folder in the app's Documents area:

```text
Surge XT/
  WHERE TO PLACE USER DATA.txt
  fx_presets/
  impulses_factory/
  impulses_3rdparty/
  modulator_presets/
  patches_factory/
  patches_3rdparty/
  skins/
  tuning_library/
  wavetables/
  wavetables_3rdparty/
```

Surge XT uses that Documents `Surge XT` folder when it exists; otherwise it falls back to the bundled `SurgeXTData` folder. The slim IPA build also removes any stale bundled `SurgeXTData` left by an earlier non-slim build.
A slim build with neither folder can launch, but factory presets and other resources from `resources/data` will be unavailable until you add the Documents folder.

To compile an .ipa file, run `./create_ipa_build.sh`. To compile a slim .ipa file, run `SURGE_IOS_BUNDLE_FACTORY_DATA=OFF ./create_ipa_build.sh`.

### Building for Raspberry Pi

Surge XT builds natively on 64-bit Raspberry Pi operating systems. Install your compiler
toolchain and run the standard CMake commands. Surge XT will _not_ build on 32-bit Raspberry Pi
systems, giving an error in Spring Reverb and elsewhere in DSP code. If you would like to work
on fixing this, see the comment in CMakeLists.txt or drop us a line on our Discord or GitHub.

As of June 2023, though, gcc in some distributions has an apparent bug which generates a
specious warning which we promote to an error. We found Surge XT compiles cleanly with
`gcc (Debian 10.2.1-6) 10.2.1 20210110`, but not with others.
Surge XT also compiles with Clang 11. The error in question takes the form:

```
/home/pi/Documents/github/surge/libs/sst/sst-filters/include/sst/filters/QuadFilterUnit_Impl.h:539:26: error: requested alignment 16 is larger than 8 [-Werror=attributes]
     int DTi alignas(16)[4], SEi alignas(16)[4];
```

If you get that error and are working on RPi, your options are:

1. Change to a gcc version which doesn't mis-tag that as an error
2. Use Clang instead of gcc, as detailed below
3. Figure out how to suppress that error in CMake just for gcc on Raspberry Pi and send us a pull request

To build with Clang:

```bash
sudo apt install clang
cmake -Bignore/s13clang -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build ignore/s13clang --target surge-xt_Standalone --parallel 3
```

### Cross-compiling for aarch64

To cross-compile for aarch64, use the CMake Linux toolchain for aarch64, as shown in the Azure pipeline here:

```
cmake -Bignore/xc64 -DCMAKE_TOOLCHAIN_FILE=cmake/linux-aarch64-ubuntu-crosscompile-toolchain.cmake -DCMAKE_BUILD_TYPE=DEBUG -GNinja
cmake --build ignore/xc64 --config Debug --target surge-testrunner
```

Of course, that toolchain makes specific choices. You can make other choices as long as (1) you set the CMake variable
`LINUX_ON_ARM` and (2) you make sure your host and your target compiler are both 64-bit.

### Cross-compiling for macOS

Surge XT cross-compiles to macOS Intel from Linux and BSD.

1. Install [osxcross](https://github.com/tpoechtrager/osxcross). Make sure to also install the `libclang_rt` library
   built by their `build_compiler_rt.sh` script.
2. Configure and build Surge XT:

```
cmake -DCMAKE_TOOLCHAIN_FILE=cmake/x86_64-apple-darwin20.4-clang.cmake -DCMAKE_FIND_ROOT_PATH=<path_to_osxcross_sdk> -Bbuild
cmake --build build
```

### Building older versions

Each version of Surge from 1.6 beta 6 or so has a branch in this repository. Just check it out and
read the associated README.

# Setting up for Your OS

## Windows

You need to install the following:

- Install [Git](https://git-scm.com/downloads)
- Install [Visual Studio 2017, 2019, or later (version 15.5 or newer)](https://visualstudio.microsoft.com/downloads/)
  - When installing Visual Studio, make sure to include CLI tools and CMake, which are included in
    'Optional CLI support' and 'Toolset for desktop' install bundles.
    This is normally as simple as going to Visual Studio Installer and installing 'Desktop development with C++' from the 'Workloads' tab.

## macOS

To build on macOS, you need `Xcode`, `Xcode Command Line Utilities`, and CMake. Once you have installed
`Xcode` from the App Store, the command line to install the `Xcode Command Line Utilities` is:

```
xcode-select --install
```

There are a variety of ways to install CMake. If you use [homebrew](https://brew.sh), you can:

```
brew install cmake
```

## Linux

Most Linux systems have CMake, Git and a modern C++ compiler installed. Make sure yours does. We test with most gccs
older than 7 or so and clangs after 9 or 10. You will also need to install a set of dependencies. If you use `apt`, do:

```bash
sudo apt install build-essential git cmake libcairo-dev libxkbcommon-x11-dev libxkbcommon-dev libxcb-cursor-dev libxcb-keysyms1-dev libxcb-util-dev libxrandr-dev libxinerama-dev libxcursor-dev libasound2-dev libjack-jackd2-dev
```

_You can find more info about Surge XT on Linux and other Unix-like distros in [this document](doc/Linux%20and%20Other%20Unix-like%20Distributions.md)._

# Continuous Integration

In addition to the build commands above, we use GitHub Actions pipelines for continuous integration. This means that each and
every pull request will be automatically built across all our environment,and a clean build on all platforms is an obvious
pre-requisite. If you have questions about our CI tools, don't hesitate to ask on
our [Discord](https://https://discord.gg/spGANHw)
server. We are grateful to Microsoft for providing Azure pipelines for free to the open-source community!

# References

- Most Surge XT-related conversation happens on the Surge Synthesizer Discord server. You can join via [this link](https://discord.gg/spGANHw).
- Discussion at [KvR](https://www.kvraudio.com) forum [here](https://www.kvraudio.com/forum/viewtopic.php?f=1&t=511922).
