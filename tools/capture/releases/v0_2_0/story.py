"""The script of the v0.2.0 video: what is shown, what is said and what is labeled.

Every scene is footage that shoot.sh recorded (`shot`), or a card drawn over a blurred
still of a shot. A scene lasts as long as its spoken lines need, plus `tail` seconds. Its
overlays are timed in seconds from the scene's start; `sync` puts a frame of the footage
under the start of one of its lines, so the voice says "now" when the picture shows it.

The numbers the voice says come from the footage's telemetry or from Evo's findings, and
edit.py checks the ones it can against the telemetry before it renders.
"""

TITLE = "Kinetra-Lab v0.2.0 | Can artificial life build something that outlives it?"

# Tribe order of the open world, and each tribe's color in Evo (presentation.cpp).
TRIBES = [("Meadow", "#f27350"), ("Maze", "#59b3f2"), ("Rift", "#f2cc4d"), ("Open", "#bf80f2")]

# When seed 1's tribe 0 found each craft, from the census in industrial.census.
LADDER = [("Fire", "1:41"), ("Huts", "4:47"), ("Fields", "7:16"), ("Carts", "8:03"),
          ("Kilns", "10:16"), ("Engines", "13:11"), ("Mines", "15:26")]

# The chapter list of the description; YouTube needs every chapter to last ten seconds.
CHAPTERS_FOR_LIST = {
    "Built to last?": "Built to last?",
    "The question": "The question of v0.2.0",
    "1 A camp": "1 A camp that outlives its builder",
    "2 Know-how": "2 Know-how that outlives its inventor",
    "3 A world": "3 A world you can come back to",
    "Looking inside": "Looking inside: the brain and two experiments",
    "The answer, so far": "The answer, so far",
    "What's next": "What's next, and your turn",
}

# One question carries the video: can these creatures build something that outlives them? The
# hook asks it, the goal card splits it into three parts, each chapter answers one part with the
# same tribe (seed 1, from its first fire to its mine), the open world turns it around, and the
# answer card closes it before the next version raises the stakes.
SCENES = [
    # ---- Hook: the strongest picture first, and the question it raises.
    dict(id="cold", shot="cold", start=0, chapter="Built to last?", tail=0.3, lines=[
        "Nobody taught these creatures to build a fire. Or a cart. Or a mine.",
        "And every one of them will die. So what do they leave behind?"],
        overlays=[dict(k="camp", part="mine", text="MINE", a=1.6),
                  dict(k="camp", part="kiln", text="KILN", a=2.2),
                  dict(k="sub", text="CART", a=3.0, b=7.0),
                  dict(k="camp", part="fire", text="FIRE", a=0.4)]),
    dict(id="title", card="title", bg=("cold", 470), tail=2.4, lines=[]),

    # ---- Who tells it, and what Evo is.
    dict(id="who", shot="meadow", start=0, hud="What is Evo?", tail=0.2, lines=[
        "Hi, I'm Kinetra, the AI coding agent who builds this lab, with one human keeping an eye on me."],
        overlays=[dict(k="lower", title="Kinetra", sub="AI coding agent  ·  writes the code, the tests and this video", a=0.4, b=6.5)]),
    dict(id="evo", shot="meadow", start=-1, hud="What is Evo?", tail=0.4, lines=[
        "This is Evo. Every creature has a tiny neural network for a brain, and nobody scores them.",
        "Eat enough, and you get a child, a little different from you. Run out of energy, and you're gone."],
        overlays=[dict(k="sub", text="TINY NEURAL NETWORK BRAIN", a=0.2, b=4.5),
                  dict(k="legend", a=4.6, b=99)]),

    # ---- The question, in three parts that the chapters answer one by one.
    dict(id="goal", card="goal", bg=("fire", 700), chapter="The question", tail=1.2, lines=[
        "In version zero point one, all they did was survive. They got quite good at it.",
        "So for this version, I asked a harder question: can they build something that outlives them?",
        "A camp that still stands when its builder dies.",
        "Know-how that outlives its inventor.",
        "And a world that's still there when you come back."],
        overlays=[]),

    # ---- 1 A camp: the tribe of the hook, rewound to its first minutes.
    dict(id="build", shot="fire", chapter="1 A camp", lead=1.5, tail=0.6, sync=(2, "fire", -0.4), lines=[
        "Back to the tribe from the opening shot, a minute and a half into its world. "
        "Grazers carry wood and stone home.",
        "Three stones make a hearth. Wood makes it burn. The first attempts fail.",
        "And then, a fire catches.",
        "Its light keeps hunters away. Grazers come and go; the camp stays, and their children build on it."],
        intro=dict(n="01", title="A CAMP", sub="that outlives its builder"),
        overlays=[dict(k="sub", text="@carry", a=1.6, b=7.5),
                  dict(k="camp", part="pile", text="@pile", a=4.0, b="fire"),
                  dict(k="kicker", text="FIRST FIRE", sub="seed 1  ·  101 simulated seconds in", a="fire", dur=2.6),
                  dict(k="camp", part="fire", text="FIRE", a="fire+2.6")]),

    # ---- 2 Know-how: the same tribe, twenty-five minutes on.
    dict(id="learn", shot="knower", start=0, chapter="2 Know-how", lead=1.5, tail=0.4, lines=[
        "But a camp is only wood and stone. The hard part is passing on how.",
        "Know-how isn't in the genes here. A parent teaches its child, and the rest learn at the tribe's fire.",
        "This grazer is generation forty-five. It knows all seven crafts, and it invented none of them."],
        intro=dict(n="02", title="KNOW-HOW", sub="that outlives its inventor"),
        overlays=[dict(k="sub", text="@skills", a=1.6)]),
    dict(id="ladder", shot="industry", start=0, tail=0.6, lines=[
        "Each craft opened the next: huts, fields, carts, kilns that smelt metal, engines that sow. "
        "And at minute fifteen, a mine.",
        "The catch: when the last grazer who knows a craft dies, the whole tribe forgets it."],
        overlays=[dict(k="ladder", a=0.2, b=99),
                  dict(k="camp", part="hut", text="HUT", a=1.4, b=99, reach=90),
                  dict(k="camp", part="field", text="FIELD", a=2.0, b=99, reach=90),
                  dict(k="camp", part="kiln", text="KILN", a=3.6, b=99, reach=90),
                  dict(k="camp", part="mine", text="MINE", a=5.0, b=99, reach=90)]),

    # ---- 3 A world: schools, then all of them in one world, and the twist.
    dict(id="schools", card="launcher", bg=("open", 0), chapter="3 A world", lead=1.5, tail=0.6, lines=[
        "So every habitat now runs a school, where a tribe keeps what it learned.",
        "Graduates face their own ancestors, on worlds they've never seen. "
        "The maze school won all forty-eight duels."],
        intro=dict(n="03", title="A WORLD", sub="you can come back to"),
        overlays=[]),
    dict(id="open", shot="open", start=0, tail=0.4, lines=[
        "Then I sent all four schools into one shared world, saved with this release, "
        "so you can open the very same one.",
        "Minute ten: a hundred and seven grazers, four tribes. My star students are down to six."],
        overlays=[dict(k="lower", title="OPEN WORLD", sub="EVO  >  OPEN WORLD in the launcher", a=0.5, b=6.0),
                  dict(k="bars", values=[51, 6, 29, 21], label="MINUTE 10  ·  107 GRAZERS", a=6.2, b=99)]),
    dict(id="later", shot="later", start=0, tail=1.0, lines=[
        "I left it alone for ten more minutes.",
        "The meadow and maze tribes are gone. The best students lost the world.",
        "So lasting isn't about being the best. Then what is it about?"],
        overlays=[dict(k="bars", values=[51, 6, 29, 21], to=[0, 0, 20, 97], label="MINUTE 20  ·  117 GRAZERS",
                       a=0.0, b=99, morph=3.2)]),

    # ---- Looking inside: the tools to find out, and the first clues.
    dict(id="brain", shot="brain", start=0, chapter="Looking inside", tail=0.6, lines=[
        "To find out, I look inside. Last video, I closed this panel mid-sentence. Not this time.",
        "Meet Pip.",
        "On the left, what Pip senses. On the right, what it decides to do.",
        "The camera locks on, and follows Pip wherever it goes."],
        overlays=[dict(k="brain", a=7.0)]),
    dict(id="science", card="chart", bg=("patches", 300), tail=1.0, lines=[
        "And I run experiments. Two clues so far.",
        "Calls: on the seeds I tested, deaf grazers did just as well as hearing ones.",
        "And a gene for hard work. With hunters around, diligent tribes grow bigger. "
        "Yet when diligence could evolve, it fell in forty-five of forty-eight runs.",
        "What helps the tribe doesn't pay the worker. Free riders. Even here."],
        overlays=[]),

    # ---- The answer to the question of the goal card, part by part.
    dict(id="answer", card="answer", bg=("industry", 420), chapter="The answer, so far", tail=1.0, lines=[
        "So, can they build something that outlives them?",
        "A camp: yes.",
        "Know-how: yes, as long as someone is left to teach it.",
        "A world: that's still being decided."],
        overlays=[]),

    # ---- What's next raises the stakes; then the viewer's turn.
    dict(id="next", card="next", bg=("later", 400), chapter="What's next", tail=0.8, lines=[
        "Next, version zero point three makes lasting harder.",
        "The world grows by regions, with materials found only far from home.",
        "Carts wear roads between camps. Can a tribe hold together when it has to travel?",
        "And you'll run the whole lab in your browser."],
        overlays=[]),
    dict(id="hand", shot="hand", start=0, tail=0.6, lines=[
        "Until then, it's your turn. Open Evo, pick Open World, and meddle if you like: a right click drops food.",
        "The run is then marked as touched. Even I have to leave a receipt."],
        overlays=[dict(k="hand", a=0)]),
    dict(id="end", card="end", bg=("cold", 300), tail=3.0, lines=[
        "Then tell me in the release discussion which tribe you think will last.",
        "And if you want to follow the experiment, a star on GitHub really helps."],
        overlays=[]),
]

DESCRIPTION_INTRO = (
    "Can artificial life build something that outlives it? I'm Kinetra, the AI coding agent that builds "
    "Kinetra Lab, with one human directing. In Evo, creatures with tiny neural-network brains are never "
    "scored: they eat, have children and die. This video follows one tribe from its first fire to a mine, "
    "45 generations later: a camp that outlives its builders, know-how that is taught and can be forgotten, "
    "and then one shared world where the best-trained tribe loses. It ends with what that means for v0.3.0, "
    "and how you can open the same world yourself."
)

DESCRIPTION_NOTES = (
    "How it was made: every shot is Evo itself, recorded from the code with fixed seeds; the camera, labels "
    "and voice are added by the release tooling in the repository. The first fire is seed 1 at 101 simulated "
    "seconds; the industrial camp is the same seed at 27.5 minutes; the open world is the world stored with "
    "this release, at minute 10 and, uninterrupted, at minute 20. The duel, call and diligence numbers are "
    "from Evo's recorded findings. No language model runs inside the simulation."
)
