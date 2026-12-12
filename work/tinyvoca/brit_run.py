#!/usr/bin/env python3
"""Run a tiny-voca step with British phonemes in place of American ones.

    venv-train/bin/python brit_run.py prepare  ...   (tiny_voca.prepare's options)
    venv-train/bin/python brit_run.py annotate ...
    venv-train/bin/python brit_run.py train    ...
    venv-train/bin/python brit_run.py say CHECKPOINT VOICE "Text to say." OUT.wav

tiny-voca's own steps, unchanged, except that every module that turns text
into phonemes, or records which phonemiser was used, gets brit_phonemes.
A checkpoint trained this way only speaks with this phonemiser, and
infer.py checks that, as it does for its own two.
"""
import hashlib, json, runpy, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / "tiny-voca" / "src"))

from tiny_voca import text  # noqa: E402
import brit_phonemes  # noqa: E402


def identity():
    fixes = brit_phonemes.FIXES.read_text(encoding="utf-8") if brit_phonemes.FIXES.exists() else ""
    return {"frontend_version": "brit-1", "phonemizer": "britfone", "symbols": list(text.SYMBOLS),
            "to_tiny": brit_phonemes.TO_TINY, "weak": sorted(brit_phonemes.WEAK),
            "fixes": hashlib.sha256(fixes.encode()).hexdigest()}


def fingerprint():
    return hashlib.sha256(json.dumps(identity(), sort_keys=True, ensure_ascii=False).encode()).hexdigest()


PATCH = {
    "phonemize": brit_phonemes.phonemize,
    "frontend_identity": identity,
    "frontend_fingerprint": fingerprint,
    "frontend_runtime": lambda: {"phonemizer": fingerprint()},
}

STEPS = {"say": None, "prepare": "tiny_voca.prepare", "annotate": "tiny_voca.annotate",
         "train": "tiny_voca.train", "infer": "tiny_voca.infer"}

if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] not in STEPS:
        sys.exit(__doc__)
    for name, value in PATCH.items():
        setattr(text, name, value)
    import importlib
    for module in ("tiny_voca.data", "tiny_voca.annotate", "tiny_voca.train", "tiny_voca.infer"):
        try:
            loaded = importlib.import_module(module)
        except ImportError:
            continue  # that step's extra packages aren't installed: not needed here
        for name, value in PATCH.items():
            if hasattr(loaded, name):
                setattr(loaded, name, value)
        if hasattr(loaded, "match_frontend"):
            loaded.match_frontend = lambda path: "british"
    step = sys.argv.pop(1)
    if step == "annotate":
        # Audiobooks have more background hiss than tiny-voca's clean data.
        # Its silence level follows each clip's noise floor, but a ceiling
        # (30 dB below the loud parts) stops it rising above hiss like
        # Karen Savage's (-48 dB), so the quiet at the ends of a clip was
        # counted as speech. 22 dB lets it follow the floor. Recorded in the
        # annotation's identity like every alignment setting.
        import dataclasses
        from tiny_voca import annotate, align
        ceiling = float(__import__("os").environ.get("SILENCE_CEILING_DB", "22"))
        annotate.AlignmentSettings = dataclasses.make_dataclass(
            "AlignmentSettings", [("silence_ceiling_below_peak_db", float, dataclasses.field(default=ceiling))],
            bases=(align.AlignmentSettings,), frozen=True)
    if step == "say":  # infer.py only offers F2 and M2; this takes any voice
        import soundfile as sf
        from tiny_voca import infer
        checkpoint, voice, words, out = sys.argv[1:5]
        model = infer.load_model(checkpoint)
        wave, _ = infer.speak_text(model, words, voice)
        sf.write(out, wave.numpy(), model.config.sample_rate)
        print("wrote", out)
        sys.exit()
    # Apple's GPU (MPS) has no 64-bit floats, but pulse_train needs them to
    # keep the phase exact over a whole clip. On MPS, build the pulse train on
    # the CPU and move it back; autograd follows the copies.
    from tiny_voca import model as tv_model
    exact_pulse_train = tv_model.pulse_train

    def pulse_train(f0, sample_rate, hop, limit=0.47, phase=None):
        if f0.device.type != "mps":
            return exact_pulse_train(f0, sample_rate, hop, limit, phase)
        wave = exact_pulse_train(f0.cpu(), sample_rate, hop, limit, None if phase is None else phase.cpu())
        return wave.to(f0.device)

    tv_model.pulse_train = pulse_train
    if step == "train":
        # On MPS, memory outside PyTorch's own count grew every step until
        # it ran out (5 GB PyTorch, 15 GB other at step 670). Hand cached
        # GPU memory back after each step.
        import torch
        from tiny_voca import train as tv_train
        each_step = tv_train.optimize_step

        def optimize_step(*args, **kwargs):
            metrics = each_step(*args, **kwargs)
            if torch.backends.mps.is_available():
                torch.mps.synchronize()
                torch.mps.empty_cache()
            return metrics

        tv_train.optimize_step = optimize_step
    sys.argv[0] = STEPS[step]
    module = importlib.import_module(STEPS[step])
    module.main()
