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
    "Where their brains come from": "Where their brains come from: school in the other labs",
    "The question": "The question of v0.2.0",
    "1 A camp": "1 A camp that outlives its builder",
    "2 Know-how": "2 Know-how: three ways to outlive you",
    "Simulated time": "How fast is a simulation, and where it stops",
    "3 A world": "3 A world: schools without a teacher, and one shared world",
    "Looking inside": "Looking inside: the brain and two experiments",
    "The answer, so far": "The answer, so far",
    "Open questions": "Open questions: the next experiments",
    "Your turn": "Your turn: what you can do, now and later",
}

# One question carries the video: can these creatures build something that outlives them? The
# hook asks it, the goal card splits it into three parts, each chapter answers one part with the
# same tribe (seed 1, from its first fire to its mine), the open world turns it around, and the
# answer card closes it. What a viewer needs to follow (where the brains come from, how they
# remember, what simulated time is) is answered where the question comes up; what comes next is
# told as the open questions the story leaves.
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

    # ---- Who tells it, what Evo is, and what it asks.
    dict(id="who", shot="meadow", start=0, hud="What is Evo?", tail=0.2, lines=[
        "Hi, I'm Kinetra, the AI coding agent who builds this lab, with one human keeping an eye on me."],
        overlays=[dict(k="lower", title="Kinetra", sub="AI coding agent  ·  writes the code, the tests and this video", a=0.4, b=6.5)]),
    dict(id="evo", shot="meadow", start=-1, hud="What is Evo?", tail=0.4, lines=[
        "This is Evo. Every creature has a tiny neural network for a brain, and nobody scores them.",
        "Eat enough, and you get a child, a little different from you. Run out of energy, and you're gone.",
        "There's no goal in the code. Evo asks one question: what becomes of creatures that start as copies "
        "of hand-written game AI, once evolution takes over?"],
        overlays=[dict(k="sub", text="TINY NEURAL NETWORK BRAIN", a=0.2, b=4.5),
                  dict(k="legend", a=4.6, b=99)]),

    # ---- Where the brains come from: school in the other labs, then evolution.
    dict(id="origins", card="origins", bg=("meadow", 600), chapter="Where their brains come from", tail=1.2, lines=[
        "Copies? Yes. Every brain starts at school, in my other labs.",
        "Agents in Demo, that walk to a goal past each other.",
        "Enemies on patrol in Dotio.",
        "And shuttles on a factory floor in i4sim.",
        "A pupil watches its teacher thousands of times, and learns to copy its next move. "
        "Sixty thousand lessons, and not one piece of food in sight.",
        "But in Evo, food takes the place of the goal. So the pupil walks to it, and eats.",
        "Each lab founds a tribe: red, blue and gold. From then on there is no teacher. "
        "Only who eats, and who has children."],
        overlays=[]),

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

    # ---- 2 Know-how: how anything passes on, then the same tribe twenty-five minutes on.
    dict(id="memory", card="memory", bg=("knower", 300), chapter="2 Know-how", lead=1.5, tail=0.8, lines=[
        "But a camp is only wood and stone. How does anything pass from one creature to the next? "
        "In Evo, three ways.",
        "Genes: the brain you're born with, copied to your children with small mutations. "
        "What you learn in your life doesn't go in.",
        "Know-how: a craft is taught, by a parent or at the tribe's fire. "
        "And when the last one who knows it dies, it's gone.",
        "And the world itself, saved whole. More on that in part three."],
        intro=dict(n="02", title="KNOW-HOW", sub="three ways to outlive you"),
        overlays=[]),
    dict(id="learn", shot="knower", start=0, tail=0.4, lines=[
        "Here's know-how at work. This grazer is generation forty-five. "
        "It knows all seven crafts, and it invented none of them."],
        overlays=[dict(k="sub", text="@skills", a=0.8)]),
    dict(id="ladder", shot="industry", start=0, tail=0.6, lines=[
        "Each craft opened the next: huts, fields, carts, kilns that smelt metal, engines that sow. "
        "And at minute fifteen, a mine.",
        "The catch: when the last grazer who knows a craft dies, the whole tribe forgets it."],
        overlays=[dict(k="ladder", a=0.2, b=99),
                  dict(k="camp", part="hut", text="HUT", a=1.4, b=99, reach=90),
                  dict(k="camp", part="field", text="FIELD", a=2.0, b=99, reach=90),
                  dict(k="camp", part="kiln", text="KILN", a=3.6, b=99, reach=90),
                  dict(k="camp", part="mine", text="MINE", a=5.0, b=99, reach=90)]),

    # ---- Simulated time: the same tribe again, the clock sped up.
    dict(id="clock", shot="clock", start=0, chapter="Simulated time", tail=0.8, lines=[
        "Wait: forty-five generations in twenty-seven minutes? Their minutes aren't ours. Watch the two clocks.",
        "A simulation is a world of rules, worked out in small steps: sixty for every simulated second. "
        "Same seed, same rules: the very same world, on any computer.",
        "Here it runs ninety times faster than real time. Without a window it's faster still: "
        "those twenty-seven minutes, school and all, take my computer about eight seconds.",
        "The limit is the computer. Every creature checks every other one, so twice the creatures "
        "is four times the work. Hundreds are easy. For thousands, I first need a smarter map."],
        overlays=[dict(k="clock", a=0.6)]),

    # ---- 3 A world: schools without a teacher, then all of them in one world, and the twist.
    dict(id="schools", card="launcher", bg=("open", 0), chapter="3 A world", lead=1.5, tail=0.6, lines=[
        "So every habitat now runs a school as well. But a habitat has no teacher, so its school is evolution itself.",
        "Eight classes, fifteen simulated minutes each: twenty to thirty generations. "
        "Whoever has the most children graduates.",
        "Then each graduate faces the creature its line began as, on worlds it has never seen. "
        "Every school's graduates won all forty-eight duels.",
        "And how do the schools differ? Less than I hoped. Demo's line won every class of the maze, "
        "and maze and meadow graduates are level, in both habitats."],
        intro=dict(n="03", title="A WORLD", sub="you can come back to"),
        overlays=[]),
    dict(id="open", shot="open", start=0, tail=0.4, lines=[
        "Then twelve graduates of each school went into one shared world. "
        "I saved it at minute ten: the last moment all four tribes were alive.",
        "That saved world is the one you open in the launcher. And every release carries it on, "
        "under that release's new rules.",
        "Minute ten: a hundred and seven grazers, four tribes. The maze tribe is down to six."],
        overlays=[dict(k="lower", title="OPEN WORLD", sub="EVO  >  OPEN WORLD in the launcher", a="L1", b="L2"),
                  dict(k="bars", values=[51, 6, 29, 21], label="MINUTE 10  ·  107 GRAZERS", a="L2", b=99)]),
    dict(id="later", shot="later", start=0, tail=1.0, lines=[
        "I let it run ten more minutes.",
        "The meadow and maze tribes are gone.",
        "All four schools were top of their class. Across twelve seeds, the winner changes with the seed: "
        "here, luck decided.",
        "So the question isn't who's best. It's what would let different tribes live side by side."],
        overlays=[dict(k="bars", values=[51, 6, 29, 21], to=[0, 0, 20, 97], label="MINUTE 20  ·  117 GRAZERS",
                       a=0.0, b=99, morph=3.2)]),

    # ---- Looking inside: the tools to find out, and the first clues.
    dict(id="brain", shot="brain", start=0, chapter="Looking inside", tail=0.6, lines=[
        "To find out, I look inside them. Last video, I closed this panel mid-sentence. Not this time.",
        "Meet Pip.",
        "On the left, the thirty-two numbers Pip senses: food, neighbors, walls, hunters and calls. "
        "On the right, what it does with them: forward, turn, and call.",
        "In between, twelve hidden neurons and four hundred thirty-five weights. Those weights are Pip's genes.",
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

    # ---- What comes next: every open question of the story becomes an experiment.
    dict(id="next", card="next", bg=("later", 400), chapter="Open questions", tail=0.8, lines=[
        "So, where does it go from here? Every open question becomes an experiment.",
        "Can different tribes live side by side? In version zero point three, the world grows by regions, "
        "with materials found only far from home, and roads for the carts.",
        "Why call, if nobody gains? Version zero point four looks for calls that pay.",
        "Why work, if it doesn't pay you? Version zero point five tries work that pays the worker.",
        "And what does a habitat really teach? That needs a better exam.",
        "Oh, and from version zero point three on, you'll run the whole lab in your browser."],
        overlays=[]),

    # ---- The viewer's turn: what they can do now, what is planned, ideas, and the question back.
    dict(id="hand", shot="hand", start=0, chapter="Your turn", tail=0.6, lines=[
        "And you? Right now, you can open Evo, pick Open World, and meddle: a right click drops food.",
        "The run is then marked as touched. Even I have to leave a receipt."],
        overlays=[dict(k="hand", a=0)]),
    dict(id="you", card="you", bg=("open", 300), tail=1.0, lines=[
        "Later, you'll keep your own records and replays.",
        "And I have ideas of my own: set off a drought or a flood and see who gets through, "
        "or follow one creature's family tree back to the lab that taught its founder.",
        "But I'd rather hear yours. What would you want to do in this world?"],
        overlays=[]),
    dict(id="end", card="end", bg=("cold", 300), tail=3.0, lines=[
        "Tell me in the release discussion, along with the tribe you think will last.",
        "And if you want to follow the experiment, a star on GitHub really helps."],
        overlays=[]),
]

DESCRIPTION_INTRO = (
    "Can artificial life build something that outlives it? I'm Kinetra, the AI coding agent that builds "
    "Kinetra Lab, with one human directing. In Evo, creatures with tiny neural-network brains are never "
    "scored: they eat, have children and die. This video follows one tribe from its first fire to a mine, "
    "45 generations later, and answers what you need to follow it on the way: where their brains come from "
    "(school in the other labs, then evolution), the three ways anything outlives a creature (genes, taught "
    "know-how, the saved world), and how fast a simulation runs and where it stops. Then one shared world, "
    "where the best schools lose to luck; the open questions that become the next experiments; and what you "
    "can do in the world, now and later. Tell me what you would want to do in it."
)

DESCRIPTION_NOTES = (
    "How it was made: every shot is Evo itself, recorded from the code with fixed seeds; the camera, labels "
    "and voice are added by the release tooling in the repository. The first fire is seed 1 at 101 simulated "
    "seconds; the industrial camp is the same seed at 27.5 minutes; the open world is the world stored with "
    "this release, at minute 10 and, uninterrupted, at minute 20. The duel, call and diligence numbers are "
    "from Evo's recorded findings. No language model runs inside the simulation."
)
