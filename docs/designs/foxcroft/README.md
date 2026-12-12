# Little Foxcroft: the cast, the ghosts and the screens

Design sheets, 12 Dec 2026. On the design canvas:
https://claude.ai/artifact/EtkZaX1SxqJLRCYApRXSe2

One style throughout: soft shaded forms, a thin coloured outline, warm light from the upper left.

## What's in this folder

The cast (Evelyn, Mrs Pettigrew, Mr Tredwell, the Wisse, a Chimney-Hob):

- `cast-line-up.png`: all five against a height rule.
- `<name>-turnaround.png`, `<name>-heads.png`: eight views; the head close up.
- `<name>-walk-cycles.jpg`: standing and eight steps in eight directions, labelled. `<name>-walk-strip.jpg`: the same, no labels.
- `<name>-idle-strip.jpg`, `-talk-strip.jpg`, `-take-strip.jpg`: three more cycles, 8 rows (directions) of 8 frames.

The screens:

- `roomN-<name>.png`: the repainted picture with its front pieces. `...-in-play.png`: the same with people in it, to judge sizes.
- `room1-door.png`, `room6-door.png`: the cottage door at four angles, outside and in. `...-door-open.png`: the room with it open.
- Room 6 is new: inside Bramble Cottage.

Ghosts and small things:

- `hound-`, `ringer-`, `lady-`, `postman-`: `turnaround.png`, `cycles.jpg` (labelled), `cycle-strip.jpg`.
- `name-wisps.png`, `fish-jump.png`, `fish-jump-strip.jpg`.

## How they're drawn

`tools/foxcroft/cast/`: the people.

- `figure.py`: the rig. Each figure is modelled once, in the round, and turned to any view.
- `person.py`: legs, arms, hands, faces. `highblossom.py`, `pettigrew.py`, `tredwell.py`, `wisse.py`, `hob.py`: one each. `ghosts.py`: the hound and the three ghosts, and the name-wisps.
- `frames.py OUT [name ...]`: the game's frames as SVG.
- `sheets.py OUT`: the cast's sheets.

`tools/foxcroft/`: the places.

- `scene.py`: the paintbox for rooms. `rooms2.py OUT`: the six rooms and their pieces as SVG. `fish.py OUT`: the fish's twelve frames.
- `sheets2.py OUT`: the room, ghost, fish and extra-cycle pictures.

The sheet scripts need `pip install cairosvg pillow`. Everything else is plain Python.

## Not done yet

- In the game since 12 Dec 2026 (`python3 tools/foxcroft/install.py`; docs/foxcroft-spec.md, "The new art"): the six rooms, the door, the fish, Evelyn's walk in eight views, the Fog-Hound. Compiled and timed, not yet seen running.
- Not in the game: the idle, talk and take cycles; the other people and ghosts; the name-wisps.
- The ghosts are a first pass, plainer than the living cast.
- The Wisse, the Hob and all the ghosts but the hound are my inventions from hints in the game's text.
