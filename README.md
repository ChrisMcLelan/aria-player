# Aria Player

Reproductor multimedia nativo para Linux escrito en **C/C++**, **GTK3** y **GStreamer**, con soporte para skins `.wsz` (incluye la skin **Bento** por defecto), visualizador **MilkDrop / projectM** en OpenGL, Media Library, emisión **SHOUTcast / Icecast** y **Karaoke IA**.

> Proyecto independiente de código abierto (licencia MIT), pensado para Linux y fácil de empaquetar en cualquier distribución o personalizar con nuevas skins `.wsz`. No está afiliado ni respaldado por terceros.

## Características

- **Audio y vídeo nativo (GStreamer):** `mp3`, `flac`, `wav`, `ogg`, `opus`, `m4a`, `aac`, `wma`, `aiff`, `ape`, `mpc`, `wv`, `mid`, `mod`, `s3m`, `xm` y reproducción de vídeo (`mp4`, `mkv`, `avi`, `webm`, `mov`, etc.).
- **Skin Bento incluida (`bento.wsz`)** y soporte para **cargar skins `.wsz` personalizadas**.
- **Ecualizador de 10 bandas**, preajustes, preamplificador, balance y normalización **ReplayGain**.
- **Visualizador MilkDrop / projectM** en OpenGL (`visualizador_milkdrop`) + visualizaciones nativas (barras, anillo radial y onda).
- **Media Library de 6 secciones:** biblioteca local, historial, marcadores, listas `.m3u`, radio online y dispositivos extraíbles.
- **Karaoke sincronizado `.lrc`** y **Karaoke IA desde YouTube** (separación vocal con `UVR-MDX-NET-Inst_HQ_3.onnx` / Demucs, acelerable en GPU con `onnxruntime-gpu`).
- **Emisión online (SHOUTcast / Icecast 2)** con control de micrófono en vivo y stream TCP local (puerto `8090`).
- **Atajos globales** (`Ctrl+Alt+P/N/B/M/L/K/V`) y **conversor de formatos** (WAV, FLAC, OGG, MP3).

## Dependencias (Ubuntu / Debian)

```bash
sudo apt install build-essential pkg-config libgtk-3-dev libx11-dev \
  libsdl2-dev libprojectm-dev libpulse-dev libgl-dev \
  gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
  gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly gstreamer1.0-libav
```

## Compilar y ejecutar

```bash
make
./aria-player
./aria-player cancion1.mp3 cancion2.flac
```

Compila con flags de endurecimiento (`-fstack-protector-strong`, `-D_FORTIFY_SOURCE=2`, `-fPIE`, `-Wl,-z,relro,-z,now`).

## Skins personalizadas

Aria Player incluye `bento.wsz` como skin por defecto. Cualquier usuario puede crear o cargar sus propias skins en formato `.wsz` desde el menú **Cargar skin (.wsz)...**

## Licencia

Distribuido bajo licencia **MIT**. Consulta el archivo [LICENSE](LICENSE) — cualquiera puede usarlo, crear skins o incluirlo en una distribución Linux conservando el aviso de copyright.
