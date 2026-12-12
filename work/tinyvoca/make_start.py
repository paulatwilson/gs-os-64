#!/usr/bin/env python3
"""Make the starting point for training our British voices.

    venv-train/bin/python make_start.py karen-savage:F2 simon-evers:M2

Takes tiny-voca's released weights and gives them more voices. Each new
voice starts as a copy of the voice after the colon (F2 is a woman, M2 a
man), which trains faster than starting from nothing. F2 and M2 stay.

Writes runs/start.pt (for train --init-from ... --new-data) and
brit-config.json (the model's configuration, for --config).
"""
import json, sys
from pathlib import Path
import torch

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "tiny-voca" / "src"))
from tiny_voca.config import Config  # noqa: E402

released = torch.load(HERE / "tiny-voca/weights/tiny-voca.pt", map_location="cpu", weights_only=True)
old = Config.from_dict(released["config"])
pairs = [arg.split(":") for arg in sys.argv[1:]]
if not pairs:
    sys.exit(__doc__)
speakers = tuple(old.speakers) + tuple(new for new, _ in pairs)
config = Config.from_dict({**old.to_dict(), "speakers": list(speakers)})
model = dict(released["model"])
for table in ("voices.weight", "frame_voices.weight"):
    rows = [model[table][old.speakers.index(s)] for s in old.speakers]
    rows += [model[table][old.speakers.index(like)].clone() for _, like in pairs]
    model[table] = torch.stack(rows)
state = {
    "format_version": released["format_version"],
    "config": config.to_dict(),
    "step": 0,
    "frontend": "released-american",
    "annotation": released["annotation"],
    "recipe": {"gan_start": 10**9},   # its critics are not in the release: train starts fresh ones
    "datasets": ["tiny-voca release"],
    "system": {"model." + k: v for k, v in model.items()},
}
(HERE / "runs").mkdir(exist_ok=True)
torch.save(state, HERE / "runs/start.pt")
(HERE / "brit-config.json").write_text(json.dumps(config.to_dict(), indent=2) + "\n")
print("voices:", ", ".join(speakers))
