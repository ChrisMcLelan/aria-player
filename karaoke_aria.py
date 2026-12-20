#!/usr/bin/env python3
"""Karaoke con IA (ARIA) para Aria Player nativo.

Uso:
    karaoke_aria.py --url URL [--salida DIR] [--titulo TITULO] [--sin-video]
    karaoke_aria.py --archivo PATH [--salida DIR] [--titulo TITULO] [--sin-video]

Imprime en la última línea de stdout la ruta del archivo final (mp4 preferido).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# Añadir site-packages de ai_env (torch, faster-whisper)
for _sp in (Path.home() / "ai_env" / "lib").glob("python*/site-packages"):
    if str(_sp) not in sys.path:
        sys.path.insert(0, str(_sp))

# Intentar reutilizar creador_musica.py (misma IA que ARIA)
CM = None
for cand in (
    Path(__file__).resolve().parent,
    Path.home() / ".local" / "share" / "aria_player",
    Path.home() / ".local" / "share" / "aria_player",
    Path(os.environ.get("ARIA_BASE", "")) / "nms-ordenador",
):
    if not cand or not cand.exists():
        continue
    if str(cand) not in sys.path:
        sys.path.insert(0, str(cand))
    try:
        import creador_musica as CM  # type: ignore
        break
    except Exception:
        CM = None

FFMPEG = shutil.which("ffmpeg") or str(Path.home() / ".local" / "bin" / "ffmpeg")
# Asegurar PATH con ffmpeg para subprocesos (Demucs)
os.environ["PATH"] = str(Path(FFMPEG).parent) + os.pathsep + os.environ.get("PATH", "")


def log(msg):
    print(msg, file=sys.stderr, flush=True)


def _entorno_karaoke() -> dict:
    env = os.environ.copy()
    # Asegurar que ffmpeg esté en PATH (Demucs lo necesita)
    ffdir = str(Path(FFMPEG).parent)
    env["PATH"] = ffdir + os.pathsep + env.get("PATH", "")
    extras = []
    for sp in (Path.home() / "ai_env" / "lib").glob("python*/site-packages"):
        if (sp / "torch").exists():
            extras.append(str(sp))
    if extras:
        env["PYTHONPATH"] = os.pathsep.join(extras) + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    return env


def run(cmd, cwd=None, timeout=600, env=None):
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd, timeout=timeout, env=env)
        if r.returncode != 0:
            log(f"[cmd] {' '.join(cmd)}\n{r.stderr[-500:]}")
        return r
    except Exception as e:
        log(f"[exc] {e}")
        return None


def buscar_demucs(python_bin):
    p = shutil.which("demucs")
    if p:
        return p
    alt = Path(python_bin).parent / "demucs"
    if alt.exists():
        return str(alt)
    # venv de ARIA
    for v in (Path.home() / ".local" / "share" / "aria_player" / "venv" / "bin" / "demucs",
              Path.home() / ".local" / "share" / "aria_player" / "venv" / "bin" / "demucs"):
        if v.exists():
            return str(v)
    return None


def descargar_youtube(url, salida, ytdlp):
    salida.mkdir(parents=True, exist_ok=True)
    cmd = [
        ytdlp, "--no-playlist", "--write-auto-subs", "--ignore-errors",
        "--sub-langs", "es,en", "--convert-subs", "vtt",
        "--ffmpeg-location", str(Path(FFMPEG).parent),
        "-f", "bestaudio/best", "-o", "%(title)s.%(ext)s", "--no-mtime", url,
    ]
    r = run(cmd, cwd=str(salida), timeout=600)
    # encontrar audio
    audio = None
    for f in sorted(salida.iterdir()):
        if f.suffix.lower() in (".m4a", ".webm", ".opus", ".mp3", ".ogg", ".wav"):
            audio = f
            break
    titulo = audio.stem if audio else "karaoke"
    return audio, titulo


def buscar_audio_separator(py_exec):
    for cand in (
        Path(py_exec).parent / "audio-separator",
        Path.home() / ".local" / "share" / "aria_player" / "venv" / "bin" / "audio-separator",
        Path.home() / ".local" / "share" / "aria_player" / "venv" / "bin" / "audio-separator",
    ):
        if cand.exists():
            return str(cand)
    return shutil.which("audio-separator")


def separar_uvr_mdx(archivo, salida, sep_bin):
    """Separa voz/instrumental con UVR-MDX-NET-Inst_HQ_3.onnx (mucho más limpio que htdemucs)."""
    modelos_dir = Path.home() / ".local" / "share" / "aria_player" / "modelos"
    modelo = "UVR-MDX-NET-Inst_HQ_3.onnx"
    if not (modelos_dir / modelo).exists():
        return None, None
    out = salida / "separado_uvr"
    out.mkdir(parents=True, exist_ok=True)
    entrada = archivo
    if not str(archivo).lower().endswith(".wav"):
        wav_tmp = salida / (Path(archivo).stem + "_entrada.wav")
        run([FFMPEG, "-y", "-i", str(archivo), "-ar", "44100", "-ac", "2", str(wav_tmp)], timeout=300)
        if wav_tmp.exists():
            entrada = wav_tmp
    cmd = [
        sep_bin,
        str(entrada),
        "--model_filename", modelo,
        "--model_file_dir", str(modelos_dir),
        "--output_dir", str(out),
        "--output_format", "WAV",
    ]
    env = {**_entorno_karaoke(), "PYTHONUNBUFFERED": "1"}
    # Reutilizar las librerías CUDA/cuDNN ya instaladas en ai_env para que ONNX use la RTX 3050
    import glob as _glob
    nv_dirs = sorted(set(
        str(Path(p).parent)
        for p in _glob.glob(str(Path.home() / ".local" / "share" / "aria_player" / "venv" / "lib" / "python*" / "site-packages" / "nvidia" / "*" / "lib" / "*.so*"))
    ))
    if nv_dirs:
        prev_ld = env.get("LD_LIBRARY_PATH", "")
        env["LD_LIBRARY_PATH"] = ":".join(nv_dirs + ([prev_ld] if prev_ld else []))
    r = run(cmd, timeout=1800, env=env)
    if r is None or r.returncode != 0:
        log(f"audio-separator falló (rc={r.returncode if r else 'None'}); usando Demucs.")
        return None, None
    inst = None
    voc = None
    for p in out.glob("*.wav"):
        nm = p.name.lower()
        if "instrumental" in nm or "no_vocals" in nm:
            inst = p
        elif "vocals" in nm:
            voc = p
    return inst, voc


def limpiar_titulo_youtube(titulo):
    import re
    t = str(titulo or "")
    # Quitar paréntesis/corchetes incluso anidados, ej. (Aplauso (TVE))
    for _ in range(3):
        nt = re.sub(r"\[[^\[\]]*\]|\([^()]*\)", " ", t)
        if nt == t:
            break
        t = nt
    t = re.sub(
        r"\b(official|oficial|video|music|audio|lyrics?|letra|hd|4k|hq|full|you\s*tube|youtube|remaster(?:ed)?)\b",
        " ",
        t,
        flags=re.IGNORECASE,
    )
    return re.sub(r"\s+", " ", t).strip(" -_·()")


def agrupar_palabras_en_frases(palabras, max_palabras=7, max_pausa=0.85):
    """Agrupa tokens sueltos de Whisper en líneas de karaoke legibles y cantables."""
    lineas = []
    grupo = []
    for p in palabras:
        txt = str(p.get("texto", "")).strip()
        if not txt:
            continue
        t = float(p.get("t", 0.0))
        fin_p = float(p.get("fin", t + 0.45))
        if grupo:
            pausa = t - grupo[-1]["fin"]
            if pausa > max_pausa or len(grupo) >= max_palabras:
                lineas.append({
                    "t": grupo[0]["t"],
                    "fin": max(grupo[-1]["fin"], grupo[0]["t"] + 1.0),
                    "texto": " ".join(g["texto"] for g in grupo),
                })
                grupo = []
        grupo.append({"t": t, "fin": fin_p, "texto": txt})
        if txt.endswith((".", "!", "?", "…")):
            lineas.append({
                "t": grupo[0]["t"],
                "fin": max(grupo[-1]["fin"], grupo[0]["t"] + 1.0),
                "texto": " ".join(g["texto"] for g in grupo),
            })
            grupo = []
    if grupo:
        lineas.append({
            "t": grupo[0]["t"],
            "fin": max(grupo[-1]["fin"], grupo[0]["t"] + 1.0),
            "texto": " ".join(g["texto"] for g in grupo),
        })
    return lineas


def separar_demucs(archivo, salida, demucs):
    out = salida / "separado"
    out.mkdir(parents=True, exist_ok=True)
    # Convertir a WAV para que Demucs no necesite ffprobe/ffmpeg
    entrada = archivo
    if not str(archivo).lower().endswith(".wav"):
        wav_tmp = salida / (Path(archivo).stem + "_entrada.wav")
        run([FFMPEG, "-y", "-i", str(archivo), "-ar", "44100", "-ac", "2", str(wav_tmp)], timeout=300)
        if wav_tmp.exists():
            entrada = wav_tmp
    r = run([demucs, "--two-stems=vocals", "-n", "htdemucs", "-o", str(out), str(entrada)], timeout=3600, env=_entorno_karaoke())
    # buscar no_vocals
    inst = None
    voc = None
    for p in out.rglob("*.wav"):
        if "no_vocals" in p.name:
            inst = p
        elif "vocals" in p.name and "no_vocals" not in p.name:
            voc = p
    return inst, voc


def buscar_letra_lrclib(titulo, dur_audio):
    if CM is not None and hasattr(CM, "_letra_lrclib"):
        try:
            lineas, info = CM._letra_lrclib(titulo, dur_audio)
            return lineas, info
        except Exception as e:
            log(f"LRCLIB error: {e}")
    return [], None


def transcribir_whisper(vocals_wav):
    try:
        from faster_whisper import WhisperModel
    except Exception:
        return []
    if CM is not None and hasattr(CM, "_palabras_whisper"):
        try:
            return CM._palabras_whisper(vocals_wav, "")
        except Exception:
            pass
    # fallback mínimo
    try:
        import numpy as np
        ff = FFMPEG
        raw = subprocess.run([ff, "-v", "error", "-i", str(vocals_wav), "-ac", "1", "-ar", "16000", "-f", "f32le", "-"],
                             capture_output=True, timeout=300, check=False).stdout
        if not raw:
            return []
        audio_np = __import__("numpy").frombuffer(raw, dtype=__import__("numpy").float32)
        modelo = WhisperModel("small", device="cpu", compute_type="int8", cpu_threads=max(2, os.cpu_count() or 4))
        segs, _ = modelo.transcribe(audio_np, language="es", word_timestamps=True, vad_filter=True,
                                    condition_on_previous_text=False)
        salida = []
        for s in segs:
            for w in (s.words or []):
                txt = (w.word or "").strip()
                if txt:
                    salida.append({"t": round(float(w.start), 3), "texto": txt})
        return salida
    except Exception as e:
        log(f"whisper error: {e}")
        return []


def actividad_voces(vocals_wav):
    if CM is not None and hasattr(CM, "_actividad_voces"):
        try:
            return CM._actividad_voces(vocals_wav)
        except Exception:
            pass
    return []


def ajustar_tiempos(lineas, intervalos, dur_audio, palabras_whisper):
    if CM is not None and hasattr(CM, "_ajustar_tiempos_letra"):
        try:
            return CM._ajustar_tiempos_letra(lineas, intervalos, dur_audio, 0.0, palabras_whisper)
        except Exception as e:
            log(f"ajustar error: {e}")
    # fallback: devolver lineas con fin estimado
    for ln in lineas:
        if "fin" not in ln:
            ln["fin"] = ln["t"] + max(1.5, min(8.5, len(ln.get("texto", "")) * 0.085))
    return lineas


def duracion_wav(ruta):
    if CM is not None and hasattr(CM, "_duracion_wav"):
        try:
            return CM._duracion_wav(ruta)
        except Exception:
            pass
    try:
        import wave
        with wave.open(str(ruta), "rb") as w:
            return round(w.getnframes() / float(w.getframerate()), 1)
    except Exception:
        return 0.0


def masterizar(src_audio, out_wav, out_mp3, titulo):
    if CM is not None and hasattr(CM, "masterizar_karaoke"):
        try:
            return CM.masterizar_karaoke(src_audio, out_wav, out_mp3, "Original", titulo)
        except Exception as e:
            log(f"masterizar error: {e}")
    # fallback: copiar
    shutil.copy2(src_audio, out_mp3)
    return {"ok": out_mp3.exists()}


def generar_lrc(lineas, salida_lrc):
    out = []
    for ln in lineas:
        t = float(ln["t"])
        mm = int(t // 60)
        ss = int(t % 60)
        cs = int(round((t - int(t)) * 100))
        out.append(f"[{mm:02d}:{ss:02d}.{cs:02d}]{ln.get('texto', '')}")
    Path(salida_lrc).write_text("\n".join(out) + "\n", encoding="utf-8")


def generar_ass(lineas, dur_audio, ruta_ass, titulo):
    if CM is not None and hasattr(CM, "_generar_ass"):
        try:
            CM._generar_ass(lineas, dur_audio, ruta_ass, titulo, "Original")
            return True
        except Exception as e:
            log(f"generar_ass error: {e}")
    return False


def render_video(ffmpeg_bin, audio_wav, lineas, dur_audio, salida, work, titulo):
    if CM is not None and hasattr(CM, "_render_video_karaoke"):
        try:
            ok, msg = CM._render_video_karaoke(ffmpeg_bin, audio_wav, lineas, dur_audio, salida, work, titulo, "Original")
            return ok
        except Exception as e:
            log(f"render_video error: {e}")
    # fallback: solo audio a mp4
    r = run([ffmpeg_bin, "-y", "-i", str(audio_wav), "-c:a", "aac", "-b:a", "192k", str(salida)], timeout=300)
    return r is not None and r.returncode == 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--url", default="")
    ap.add_argument("--archivo", default="")
    ap.add_argument("--salida", default="")
    ap.add_argument("--titulo", default="")
    ap.add_argument("--sin-video", action="store_true")
    ap.add_argument("--python", default=sys.executable)
    args = ap.parse_args()

    if args.salida:
        salida = Path(args.salida)
    else:
        salida = Path.home() / ".local" / "share" / "aria_player" / "karaoke" / str(int(__import__("time").time() * 1e6))
    salida.mkdir(parents=True, exist_ok=True)

    ytdlp = shutil.which("yt-dlp")
    if not ytdlp:
        # venv
        for cand in (Path(args.python).parent / "yt-dlp", Path.home() / ".local" / "share" / "aria_player" / "venv" / "bin" / "yt-dlp"):
            if cand.exists():
                ytdlp = str(cand)
                break
    demucs = buscar_demucs(args.python)

    audio = None
    titulo = args.titulo
    if args.url:
        if not ytdlp:
            print("ERROR: falta yt-dlp", file=sys.stderr)
            sys.exit(1)
        audio, t = descargar_youtube(args.url, salida, ytdlp)
        if not titulo:
            titulo = t
    elif args.archivo:
        src = Path(args.archivo)
        if not src.exists():
            print("ERROR: archivo no existe", file=sys.stderr)
            sys.exit(1)
        audio = src
        if not titulo:
            titulo = src.stem
    else:
        print("ERROR: falta --url o --archivo", file=sys.stderr)
        sys.exit(1)

    if not audio or not audio.exists():
        print("ERROR: no se encontró audio", file=sys.stderr)
        sys.exit(1)

    log(f"Audio: {audio}")
    log(f"Demucs: {demucs}")

    inst_wav = None
    vocals_wav = None
    sep_bin = buscar_audio_separator(args.python)
    if sep_bin:
        log(f"Audio-separator: {sep_bin}")
        inst_wav, vocals_wav = separar_uvr_mdx(audio, salida, sep_bin)
    if not inst_wav and demucs:
        inst_wav, vocals_wav = separar_demucs(audio, salida, demucs)
    if not inst_wav:
        print("ERROR: No se pudo separar la voz (ni UVR-MDX-NET ni Demucs).", file=sys.stderr)
        sys.exit(1)

    dur = duracion_wav(inst_wav) if str(inst_wav).endswith(".wav") else duracion_wav(audio)
    if not dur:
        dur = 240.0

    # letra (limpiar ruido típico de títulos de YouTube antes de buscar en LRCLIB)
    titulo_limpio = limpiar_titulo_youtube(titulo) or titulo
    log(f"Título limpio letra: {titulo_limpio}")
    lineas = []
    if CM is not None:
        try:
            ls, _ = buscar_letra_lrclib(titulo_limpio, dur)
            if not ls and titulo_limpio != titulo:
                ls, _ = buscar_letra_lrclib(titulo, dur)
            if ls:
                lineas = ls
        except Exception as e:
            log(f"lrclib: {e}")

    # alinear con whisper si hay vocals
    if vocals_wav and vocals_wav.exists():
        palabras = transcribir_whisper(vocals_wav)
        intervalos = actividad_voces(vocals_wav)
        if lineas:
            lineas = ajustar_tiempos(lineas, intervalos, dur, palabras)
        elif palabras:
            # Agrupar palabras de Whisper en frases cantables (nunca 1 palabra por línea)
            lineas = agrupar_palabras_en_frases(palabras)

    # (el .lrc se genera más abajo con el nombre del archivo karaoke)

    # masterizar audio
    out_wav = salida / (Path(audio).stem + "_karaoke.wav")
    out_mp3 = salida / (Path(audio).stem + "_karaoke.mp3")
    try:
        masterizar(inst_wav, out_wav, out_mp3, titulo)
    except Exception as e:
        log(f"masterizar: {e}")
        shutil.copy2(inst_wav, out_mp3)

    final_audio = out_mp3 if out_mp3.exists() else (out_wav if out_wav.exists() else inst_wav)

    # generar .lrc con el mismo nombre que el archivo reproducido
    if lineas:
        lrc_path = salida / (Path(final_audio).stem + ".lrc")
        generar_lrc(lineas, lrc_path)
        log(f"LRC: {lrc_path}")

    # generar video
    final = str(final_audio)
    if not args.sin_video and lineas:
        work = salida / "work"
        work.mkdir(parents=True, exist_ok=True)
        ass_path = work / "letra.ass"
        if generar_ass(lineas, dur, ass_path, titulo):
            mp4_path = salida / (Path(audio).stem + "_karaoke.mp4")
            audio_for_video = out_wav if out_wav.exists() else inst_wav
            ok = render_video(FFMPEG, audio_for_video, lineas, dur, mp4_path, work, titulo)
            if ok and mp4_path.exists():
                final = str(mp4_path)
                log(f"MP4: {mp4_path}")

    # limpiar archivos temporales pesados si el resultado final existe
    if Path(final).exists():
        for tmp_f in salida.glob("*_entrada.wav"):
            try:
                tmp_f.unlink()
            except Exception:
                pass
        for tmp_d in (salida / "separado", salida / "separado_uvr", salida / "work"):
            if tmp_d.is_dir():
                shutil.rmtree(tmp_d, ignore_errors=True)

    # imprimir ruta final (última línea) y guardarla
    print(final)
    try:
        (salida / "resultado.txt").write_text(final + "\n", encoding="utf-8")
    except Exception:
        pass
    sys.exit(0)


if __name__ == "__main__":
    main()
