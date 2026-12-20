#!/usr/bin/env bash
set -e
DATA="$HOME/.local/share/aria_player"
VENV="$DATA/venv"
mkdir -p "$DATA"
if [ ! -d "$VENV" ]; then
  python3 -m venv "$VENV"
fi
"$VENV/bin/pip" install --upgrade pip
"$VENV/bin/pip" install torch torchvision torchaudio --index-url https://download.pytorch.org/whl/cpu
"$VENV/bin/pip" install "demucs" requests numpy
"$VENV/bin/pip" install faster-whisper || true
"$VENV/bin/pip" install yt-dlp || true
# Pre-descargar modelo Whisper small
"$VENV/bin/python" -c "from faster_whisper import WhisperModel; WhisperModel('small', device='cpu', compute_type='int8')" 2>/dev/null || true
# Copiar creador_musica.py si está disponible
for src in "$DIR/creador_musica.py"; do
  if [ -f "$src" ]; then
    cp "$src" "$DATA/creador_musica.py"
  fi
done
# Copiar karaoke_aria.py junto al programa si existe
if [ -f "$(dirname "$0")/karaoke_aria.py" ]; then
  cp "$(dirname "$0")/karaoke_aria.py" "$DATA/karaoke_aria.py"
fi
# Comprobar ffmpeg
if ! command -v ffmpeg >/dev/null 2>&1 && [ ! -x "$HOME/.local/bin/ffmpeg" ]; then
  echo "AVISO: falta ffmpeg. Instálalo (sudo apt install ffmpeg)."
fi
echo "Entorno de karaoke instalado en $VENV"
echo "Modelo Demucs se descargará en el primer uso."