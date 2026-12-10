# Slide Player

Build the Mac app with `sh tools/slide-player/build.sh`. Open
`build/Slide Player.app` and press **⌘O** to choose an HTML deck. The app
reopens the last deck next time. For hosted decks use **⇧⌘O**.

Capture the **Slide Player** window. It starts at 16:9 and keeps that
ratio when resized. **⌃⌘F** toggles macOS full screen. Slide navigation
and animations are handled by the deck itself. The GS/OS decks support
the arrow keys.

The deck navigation strip is hidden by default. Press **⇧⌘N** to show it
again. New decks can mark their navigation strip with
`data-slide-player-controls` to have the player hide it during capture.

Relative artwork loads from the deck's folder or its enclosing Git
checkout, including linked worktrees.
