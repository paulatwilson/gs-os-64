"""cast.py: Little Foxcroft's people, in the order they're met."""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))   # svg.py is next door
from highblossom import Evelyn
from pettigrew import Pettigrew
from tredwell import Tredwell
from wisse import Wisse
from hob import Hob

CAST = [Evelyn(), Pettigrew(), Tredwell(), Wisse(), Hob()]
