# Bastard Cat: game spec

9 Dec 2026 · **Draft 1**, from Paul's two pitch notes and Codex's mock-ups ([work/bastard-cat-mockups.html](../work/bastard-cat-mockups.html)). Nothing built yet.

A stealth game where you're not saving the world. You're making it worse, one glass at a time.

Marked **(to check)**: guesses Paul may want to change. Marked **(Paul writes)**: placeholders for Paul's own lines.

## The idea

- You are the cat. The camera sits low, at cat height. The house is huge: table legs are pillars, the sofa is a mountain, the kitchen counter is forbidden paradise.
- Cause as much chaos as you can before your human catches you.
- **One run = one day** in the house. It ends when the human goes to bed.

## Look

- Chunky pixel art, **isometric**, like the mock-ups.
- Big, silly little animations: tail flicks, slow paw pushes, zoomies.
- Runs on the GPU through Foundry, in one Toolbox window, like the other GPU games.
- Screen size: 320×200 pixels, scaled up. **(to check)**

## The house

Draft 1 has one floor and five rooms. **(to check)**

| Room | Good for |
|---|---|
| Kitchen | Counter, glasses, food bowl |
| Living room | Sofa, plant, the window to the front garden |
| Study | Laptop, desk, papers |
| Bathroom | Toilet roll |
| Bedroom | The bed, the human's face at 4 a.m. |

Doors can be open or shut. A shut door is **unacceptable**.

## Controls

| Key | Does |
|---|---|
| Arrow keys or WASD | Sneak (hold Shift to run) |
| E (hold) | Do the thing (push, unroll, scratch, scream); at a shut door, demand it |
| **Space (hold)** | **INNOCENT** pose: freeze and look sweet |
| H | Hiss (hold for the war cry) |
| E at an intruder's window | Smack the glass |
| Z | Nap (time flies; any key wakes you) |
| P / M | Pause / music |

Built 9 Dec 2026: no jumping. The sofa and the bed you can walk onto.

## Bastard Points

Each trick is a little action you hold down. Taking longer scores more, but it's riskier.

| Trick | Points | Notes |
|---|---|---|
| Push a glass off a table, slowly | 50 | Bonus ×2 if the human is watching (eye contact) and you don't get caught |
| Sit on the laptop during a call | 80 | Only when the human is on a call |
| Unroll a whole toilet roll | 40 | Hold E; the roll gets smaller |
| Scream for food, bowl already full | 20 | Bowl at 87% counts as empty |
| Knock over the plant, then look scared | 60 | Press I straight after for the bonus |
| Sprint across the human's face at 4 a.m. | 100 | Only in the night part of the day |

Numbers are first guesses. **(to check)**

## The human

- Follows a **routine**: breakfast, work at the laptop, calls, lunch, telly, bed. Times on a clock at the top.
- Hears noises. A smash makes them come and look.
- Has a **view cone**. If it touches you while you're doing a trick, you're caught.
- **INNOCENT**: press I before the cone reaches you. You freeze in a sweet pose. If you're not next to the mess, they believe you. If you are, they don't.
- **Caught**: you're carried out and banished from that room for a while. Three catches and the day ends early. **(to check)**
- **"It was their fault"**: if the human finds a mess but didn't see you, they blame themselves. That's a bonus at the end of the day.

## Intruders

Every so often a strange cat turns up outside. You get a warning: a flick of movement, a shape in the corner. Run to the right window before they get too comfy (a bar fills up).

At the window you can **puff up**, **hiss**, **smack the glass** or **war cry**. Each cat needs a different answer:

| Intruder | How to beat them |
|---|---|
| The Stare Merchant | Sits and stares. Stare back (hold still) longer than they do. |
| The Garden King | Strolls past. Follow from window to window, yelling. |
| The Flirt | Rolls about on the path. Confusing. Hiss anyway. |
| Orange Dave | No plan. Might wander off on his own. Can you risk it? |
| Your reflection | Rare. You must still defend the kingdom. |

- Win: **Territory Points** and a short victory zoomie.
- The catch: loud defending makes noise. The human comes to look, and may find you next to that plant you knocked over earlier.

## End of the day

The human goes to bed. A score card:

- Chaos caused (Bastard Points)
- Territory Points
- Naps taken (lie in a sunny spot; it also passes time)
- Blamed themselves: how many messes the human thought were their fault
- A title for the day, e.g. *"Minor Menace"*, *"Agent of Gravity"*, *"Absolute Bastard"* **(Paul writes: more)**

## The cat's thoughts

Little speech bubbles at the top of the screen. Examples:

- "The human has placed a fragile object on my shelf again."
- "Food bowl: only 87% full. This is neglect."
- "They have closed a door. Unacceptable."

**(Paul writes: more)**

## Sound

- Glass smash, pot thud, paper unrolling, meows, hisses, the war cry.
- Little music loop that gets tense when the human is close. **(to check)**

## Build order

1. One room, the cat walking about, isometric drawing on the GPU.
2. Jump onto things. One glass to push off.
3. The human: routine, view cone, caught, INNOCENT.
4. All five rooms and all six tricks.
5. Intruders.
6. Day clock, end-of-day score card, thoughts.
7. Title screen, sound, polish.
