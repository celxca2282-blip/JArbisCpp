# voice_helper.py — мост C++ ↔ Python JArbis (STT/TTS)

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path


def _emit_level(level: float) -> None:
    """Отправляет уровень микрофона в stderr для C++ HUD."""
    try:
        payload = {"level": max(0.0, min(1.0, float(level)))}
        print(json.dumps(payload, ensure_ascii=False), file=sys.stderr, flush=True)
    except Exception:
        pass


def _list_voices() -> int:
    """Возвращает пресеты голосов и статус скачанных Piper-моделей."""
    from jarvis.voice import piper_tts  # noqa: E402
    from jarvis.voice import tts_module  # noqa: E402

    presets = []
    for preset_id, label, settings in tts_module.VOICE_PRESETS:
        engine = (settings.get("TTS_ENGINE") or "piper").strip().lower()
        piper_vid = settings.get("PIPER_VOICE", "")
        downloaded = True
        if engine == "piper":
            downloaded = piper_tts.model_on_disk(piper_vid)
        presets.append(
            {
                "id": preset_id,
                "label": label,
                "engine": engine,
                "piper_voice": piper_vid,
                "tts_voice": settings.get("TTS_VOICE", ""),
                "tts_rate": settings.get("TTS_RATE", "+0%"),
                "tts_pitch": settings.get("TTS_PITCH", "+0Hz"),
                "offline": engine in ("piper", "silero"),
                "downloaded": downloaded,
            }
        )
    piper_voices = [
        {"id": vid, "label": lbl, "downloaded": piper_tts.model_on_disk(vid)}
        for vid, lbl in piper_tts.PIPER_VOICE_OPTIONS
    ]
    print(json.dumps({"presets": presets, "piper_voices": piper_voices}, ensure_ascii=False))
    return 0


def _preview_voice(preset_id: str) -> int:
    """Короткое превью выбранного пресета."""
    from jarvis.voice import tts_module  # noqa: E402

    settings = tts_module.get_voice_preset(preset_id)
    if not settings:
        return 1
    tts_module.preview_voice(
        engine=settings.get("TTS_ENGINE"),
        edge_voice=settings.get("TTS_VOICE"),
        piper_voice=settings.get("PIPER_VOICE"),
        rate=settings.get("TTS_RATE"),
        pitch=settings.get("TTS_PITCH"),
    )
    print("ok")
    return 0


def _download_voice(voice_id: str) -> int:
    """Скачивает Piper-модель на диск."""
    from jarvis.voice import piper_tts  # noqa: E402

    if not voice_id:
        return 1
    ok = piper_tts.download_model(voice_id)
    payload = {"ok": ok, "voice_id": voice_id, "downloaded": piper_tts.model_on_disk(voice_id)}
    print(json.dumps(payload, ensure_ascii=False))
    return 0 if ok else 1


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "mode",
        choices=[
            "listen",
            "speak",
            "mic_test",
            "list_mics",
            "list_voices",
            "preview_voice",
            "download_voice",
            "reload_voice",
        ],
    )
    parser.add_argument("--text", default="")
    parser.add_argument("--text-file", default="")
    parser.add_argument("--root", required=True)
    parser.add_argument("--stream-levels", action="store_true")
    parser.add_argument("--preset-id", default="")
    parser.add_argument("--voice-id", default="")
    args = parser.parse_args()

    # UTF-8 для JSON с символами пресетов (◆ ● ○)
    if hasattr(sys.stdout, "reconfigure"):
        try:
            sys.stdout.reconfigure(encoding="utf-8")
        except Exception:
            pass

    root = Path(args.root)
    if not (root / "main.py").exists():
        return 1

    sys.path.insert(0, str(root))
    import config  # noqa: E402

    config.ensure_data_dirs()

    on_level = _emit_level if args.stream_levels or args.mode == "mic_test" else None

    if args.mode == "listen":
        from jarvis.voice.wake_word_module import wait_for_jarvis  # noqa: E402
        from jarvis.voice import stt_module  # noqa: E402

        if not wait_for_jarvis():
            print(json.dumps({"text": "", "logprob": None}, ensure_ascii=False), end="")
            return 0
        text, logprob = stt_module.listen_with_confidence(on_level=on_level)
        if on_level:
            _emit_level(0.0)
        print(json.dumps({"text": text or "", "logprob": logprob}, ensure_ascii=False), end="")
        return 0

    if args.mode == "mic_test":
        from jarvis.voice import stt_module  # noqa: E402

        text, logprob = stt_module.listen_mic_test(max_duration_sec=4.0, on_level=on_level)
        if on_level:
            _emit_level(0.0)
        print(json.dumps({"text": text or "", "logprob": logprob}, ensure_ascii=False), end="")
        return 0

    if args.mode == "speak":
        from jarvis.voice.tts_module import speak  # noqa: E402

        msg = args.text
        if args.text_file:
            msg = Path(args.text_file).read_text(encoding="utf-8")
        speak(msg.strip())
        return 0

    if args.mode == "list_mics":
        from jarvis.voice import stt_module  # noqa: E402

        devices = stt_module.list_input_devices()
        payload = [{"id": dev_id, "label": label} for dev_id, label in devices]
        print(json.dumps(payload, ensure_ascii=False))
        return 0

    if args.mode == "list_voices":
        return _list_voices()

    if args.mode == "preview_voice":
        return _preview_voice((args.preset_id or "").strip())

    if args.mode == "download_voice":
        return _download_voice((args.voice_id or "").strip())

    if args.mode == "reload_voice":
        config.load_gui_settings()
        from jarvis.voice import stt_module, tts_module  # noqa: E402

        tts_module.reload_tts_settings()
        stt_module.reload_stt_model_if_needed()
        print("ok")
        return 0

    return 1


if __name__ == "__main__":
    raise SystemExit(main())
