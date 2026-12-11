"""Put together a four-line verse from draft couplets about familiar subjects."""
import re


# Each half has two alternatives. Each alternative is a whole rhyming couplet.
COUPLETS = {
    'kittens': (
        (('A kitten chased a ribbon down the hall', 'Then slid headfirst beneath a woolly shawl.'),
         ('A kitten found a button on the stairs', 'And batted it between the kitchen chairs.')),
        (('When evening came, it curled up in a heap', 'And purred until the house had gone to sleep.'),
         ('The moon looked in and saw it tucked up tight', 'With one pink nose still peeping at the night.')),
    ),
    'robots': (
        (('A little robot stamped across the floor', 'And hummed a tune beside the workshop door.'),
         ('Two robots heard the rain come tapping down', 'And danced in boots they borrowed from the town.')),
        (('They kept the beat until their lights went low', 'Then plugged themselves back in for one last go.'),
         ('At closing time they switched their torches out', 'And dreamt of things that robots dream about.')),
    ),
    'computers': (
        (('My little computer blinks at me at night', 'And keeps the room awake with greenish light.'),
         ('The old computer whirred across the room', 'And filled the dark with one small square of bloom.')),
        (('I type a line and hear a little beep', 'Then save my work and let the whole thing sleep.'),
         ('The cursor waits for one last thing to say', 'Before I close the lid and end the day.')),
    ),
}


def make_verse(subject, rng):
    topic = re.sub(r'[^a-z ]', '', subject.casefold()).strip()
    topic = {'a kitten': 'kittens', 'a robot': 'robots', 'a computer': 'computers'}.get(topic, topic)
    choices = COUPLETS.get(topic)
    if choices is None:
        return None
    return '\n'.join(line for part in choices for line in rng.choice(part))
