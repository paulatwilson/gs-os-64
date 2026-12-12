#!/bin/sh
# Jetmobile, the milk round, written in Tinker (docs/jetmobile-spec.md,
# "Built in Tinker"). A Tinker project: tinker/games/jetmobile.
#   tools/tests/jetmobile-test.sh
# No leak option: the game adds nothing to Tinker's libraries.
# Builds, puts the project in Documents/Tinker/Projects/jetmobile, and
# starts GS/OS. Then in GS/Term:
#   cd Documents/Tinker/Projects/jetmobile
#   tinker                  builds it: "Jetmobile 1.0.1: made"
#   tinker deploy
#   Jetmobile check         every line starts "ok", none "FAIL"
#   open Jetmobile
# What you should see and hear:
#   the title: dawn, the grid road, JETMOBILE drops in with a flash, the
#     Jetmobile roars past now and then; the theme plays
#   Space: Dave asks your name (and says it in VoxBox); type it, Enter
#   the dairy: the orders board; Left/Right choose crates; Space (or S)
#   the road: Right speeds up, Left slows (and reverses when stopped),
#     Up/Down change lane, Space boosts (watch JET HEAT); at the sign,
#     Down into the lay-by and stop
#   the doorstep: walk with the arrows, Space at the float grabs a
#     bottle, Space at the step puts them down; dodge the traffic, the
#     dog, the cat and the hidden muck; back to the float to finish
#   P pauses, M turns the music off and on; the clock runs to 7:00
PROJECTS='tinker/games/jetmobile|jetmobile|Jetmobile'
. "$(dirname "$0")/tinker-test.sh"
