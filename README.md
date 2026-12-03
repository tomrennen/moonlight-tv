# Moonlight TV

> [!NOTE]
> **This is a personal fork** of [mariotaku/moonlight-tv](https://github.com/mariotaku/moonlight-tv) that adds
> **5.1 surround over Dolby Digital (AC-3)** for webOS TVs. The changes live on the `ac3-surround` branch. For the
> regular app, use upstream.

## About this fork: 5.1 surround as AC-3

### The problem

On webOS 4 TVs (for example the LG C9) Moonlight TV always plays **stereo**, even when the host streams real 5.1 and
the TV passes Dolby 5.1 from other apps (such as Netflix) to an eARC soundbar. The webOS 4 NDL audio module in
[ss4s](https://github.com/mariotaku/ss4s) only reports 6 channels when AAC or AC-3 is requested. Moonlight TV only
asked for PCM and Opus, so every audio backend fell back to 2 channels.

### What this fork changes

* **AC-3 re-encoding.** When 5.1 is selected and the audio module accepts AC-3, the 6-channel Opus stream from the host
  is decoded and re-encoded to AC-3 at 640 kbps with a small static libavcodec (`ac3_fixed` encoder). The bitstream
  goes to the TV's native player, so an eARC soundbar receives Dolby Digital 5.1 instead of stereo PCM.
* **New setting** under *Settings → Audio*: "Send surround as Dolby Digital (AC-3)". It is on by default and stored as
  `surround_ac3` in the `[audio]` section of the settings file. Restart the app after changing it. If AC-3 cannot be
  opened, the app falls back to the normal PCM/Opus path.
* **Capability query** now includes AC-3, so the 5.1 option shows up on webOS 4.
* **Channel order** follows the AC-3 5.1 layout (FL, FR, FC, LFE, SL, SR). With a Sunshine-based host the decoder
  output already arrives in that order, so the default map is the identity. For testing other hosts it can be
  overridden with a line `map=a,b,c,d,e,f` (source channel index per AC-3 channel) in `/tmp/moonlight-ac3.conf`.
* **ss4s submodule** points to [tomrennen/ss4s](https://github.com/tomrennen/ss4s/tree/ac3-surround) (branch
  `ac3-surround`). That branch enables audio in the webOS 4 SMP (Starfish) module, fixes its audio-only PTS timeline
  (audio was 0.5–1 s late), and stops log spam. Experimental pipeline knobs can be set in `ss4s-smp.conf`
  (`key=value` per line) in the app's `conf` folder.
* A crash fix in the launcher when a cover image finishes loading after its tile was deleted.

The added latency from AC-3 encoding is about 40 ms. Everything else (video, input, the stereo path) is unchanged.

### Building

Clone with submodules, so you get the forked ss4s:

```sh
git clone --recurse-submodules -b ac3-surround https://github.com/tomrennen/moonlight-tv.git
```

The AC-3 encoder is only built when CMake finds `libavcodec` and `libavutil` through pkg-config (option
`ENABLE_AC3_ENCODER`, on by default). Without them the app builds and behaves like upstream.

1. Install the webOS toolchain
   ([buildroot-nc4](https://github.com/openlgtv/buildroot-nc4/releases), `arm-webos-linux-gnueabi_sdk-buildroot`)
   to `/opt`.
2. Cross-compile a minimal static FFmpeg (only the AC-3 encoders and libavutil) into the toolchain sysroot, for
   example with FFmpeg 7.1:

   ```sh
   ./configure --prefix=/usr/local --enable-cross-compile --target-os=linux --arch=arm --cpu=cortex-a9 \
     --cross-prefix=$SDK/bin/arm-webos-linux-gnueabi- --sysroot=$SYSROOT --pkg-config=pkg-config \
     --enable-static --disable-shared --enable-pic --disable-programs --disable-doc --disable-network \
     --disable-autodetect --disable-everything --disable-avformat --disable-avdevice --disable-avfilter \
     --disable-swscale --disable-postproc --disable-swresample --enable-encoder=ac3_fixed,ac3 --enable-neon
   make -j$(nproc) && make install DESTDIR=$SYSROOT
   ```

3. Build the `.ipk`:

   ```sh
   export PKG_CONFIG_PATH=$SYSROOT/usr/local/lib/pkgconfig
   ./scripts/webos/easy_build.sh -DCMAKE_BUILD_TYPE=Release -DENABLE_AC3_ENCODER=ON
   ```

   Check that `HAVE_AC3_ENCODER` is set in the generated `config.h`.

### Installing and rolling back

The package keeps the stock app id `com.limelight.webos`, so it **replaces** the official Moonlight TV and keeps your
paired hosts and settings. Install the `.ipk` with
[dev-manager-desktop](https://github.com/webosbrew/dev-manager-desktop) or `ares-install`. To go back, install the
official IPK from the [upstream releases](https://github.com/mariotaku/moonlight-tv/releases/latest) over it.

### Status

This is experimental and tested on one setup only: LG OLED55C9 (webOS 4.5) with a JBL Bar 800 on eARC, streaming
from a Sunshine-based host that sends 5.1 Opus. Things to check on your own setup: whether the soundbar reports Dolby
instead of PCM, whether the rear speakers only play rear channels (for example with a 5.1 channel test), crackling,
and A/V sync in games.

---

Moonlight TV is a community version of [Moonlight GameStream Client](https://moonlight-stream.org/), made for large
screens. It works on LG webOS powered TVs, and Raspberry Pi running Raspbian.

![Download Stats](https://img.shields.io/github/downloads/mariotaku/moonlight-tv/total)

## Features

* High performance streaming for webOS
* UI optimized for large screen and remote controller
* Supports up to 4 controllers
* Easy to port to other OSes (Now runs on macOS, Arch, Debian, Raspbian and Windows)

## Screenshots

![Launcher](https://user-images.githubusercontent.com/830358/141690137-529d3b94-b56a-4f24-a3c5-00a56eb30952.png)

![Settings](https://user-images.githubusercontent.com/830358/147389849-6907f614-dbd4-4c24-987e-1a214a9680d0.png)

![In-game Overlay](https://user-images.githubusercontent.com/830358/141690146-27ee2564-0cc8-43ef-a5b0-54b8487dda1e.png)
_Screenshot performed on TV has lower picture quality. Actual picture quality is better._

## Download

### For webOS

[Easy installation with dev-manager-desktop](https://github.com/webosbrew/dev-manager-desktop) (recommended)

Or download IPK from [Latest release](https://github.com/mariotaku/moonlight-tv/releases/latest)

### For Raspbian

Download DEB from [Latest release](https://github.com/mariotaku/moonlight-tv/releases/latest)

## [Documentations](https://github.com/mariotaku/moonlight-tv/wiki)

## Credits

* [moonlight-embedded](https://github.com/irtimmer/moonlight-embedded), for original libgamestream and decoder
  components