# Aria Player

![License: MIT](https://img.shields.io/badge/license-MIT-4fd1a5.svg)
![Platform: Linux](https://img.shields.io/badge/platform-Linux-222831.svg)
![Built with: C11 · GTK3 · GStreamer](https://img.shields.io/badge/built%20with-C11%20%C2%B7%20GTK3%20%C2%B7%20GStreamer-38bdf8.svg)

<p align="center">
  <img src="docs/screenshot.png" alt="Aria Player Bento Skin" width="420">
</p>

**English** · [Español](#español)

---

**Aria Player** is a lightweight, native Linux media player written in **C/C++**, **GTK3**, and **GStreamer**. It ships with a custom **Bento** skin (`bento.wsz`), supports user-made `.wsz` skins, includes a **MilkDrop / projectM** OpenGL visualizer, a 6-section Media Library, **SHOUTcast / Icecast** broadcasting, and **GPU-accelerated AI Karaoke**.

> Independent open-source project under the MIT License — designed to be easy to theme with custom `.wsz` skins and easy for Linux distributions to package. Not affiliated with or endorsed by third parties.

## Features

- **Native audio & video (GStreamer):** `mp3`, `flac`, `wav`, `ogg`, `opus`, `m4a`, `aac`, `wma`, `aiff`, `ape`, `mpc`, `wv`, `mid`, `mod`, `s3m`, `xm`, plus video playback (`mp4`, `mkv`, `avi`, `webm`, `mov`, etc.).
- **Skin support:** ships with `bento.wsz` as the default skin and lets anyone create or load custom `.wsz` skins.
- **10-band Equalizer**, presets, preamp, balance, and **ReplayGain** normalization.
- **MilkDrop / projectM OpenGL visualizer** (`visualizador_milkdrop`) plus built-in native visualizations (bars, radial ring, waveform).
- **6-section Media Library:** local library, history, bookmarks, `.m3u` playlists, online radio, and removable devices.
- **Karaoke (`.lrc` & YouTube AI):** synchronized `.lrc` lyrics and YouTube vocal removal powered by `UVR-MDX-NET-Inst_HQ_3.onnx` (GPU via `onnxruntime-gpu`, Demucs fallback) with phrase grouping and auto-cleanup.
- **Online streaming (SHOUTcast / Icecast 2):** live microphone mixing, `0600` config protection, and local TCP stream server (port `8090`).
- **Global hotkeys** (`Ctrl+Alt+P/N/B/M/L/K/V`) and **format converter** (WAV, FLAC, OGG, MP3).

## Build Dependencies (Ubuntu / Debian)

```bash
sudo apt install build-essential pkg-config libgtk-3-dev libx11-dev \
  libsdl2-dev libprojectm-dev libpulse-dev libgl-dev \
  gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
  gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly gstreamer1.0-libav
```

## Build & Run

```bash
make
./aria-player
./aria-player track1.mp3 track2.flac
```

Compiled with hardening flags (`-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2`, `-fPIE`, `-Wl,-z,relro,-z,now`).

## Custom Skins

Anyone can design and load custom `.wsz` skins from the player menu (**Cargar skin (.wsz)...**).

## License

Released under the **MIT License** — see [LICENSE](LICENSE).

---

## Español

**Aria Player** es un reproductor multimedia nativo para Linux escrito en **C/C++**, **GTK3** y **GStreamer**, con la skin **Bento** (`bento.wsz`) por defecto, soporte para crear y cargar skins `.wsz` personalizadas, visualizador **MilkDrop / projectM** en OpenGL, Media Library de 6 secciones, emisión **SHOUTcast / Icecast** y **Karaoke IA** acelerable en GPU (`UVR-MDX-NET-Inst_HQ_3.onnx` / Demucs).

> Proyecto independiente de código abierto (licencia **MIT**), fácil de personalizar con skins propias y de empaquetar en cualquier distribución Linux. No está afiliado ni respaldado por terceros.

### Compilar y ejecutar

```bash
sudo apt install build-essential pkg-config libgtk-3-dev libx11-dev \
  libsdl2-dev libprojectm-dev libpulse-dev libgl-dev \
  gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
  gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly gstreamer1.0-libav
make
./aria-player
```

### Licencia

Distribuido bajo licencia **MIT** — consulta [LICENSE](LICENSE).
