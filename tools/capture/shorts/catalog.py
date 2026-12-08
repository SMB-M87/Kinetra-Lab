"""The ten shorts of week 1 and the texts the user posts with them.

Every short has a number, a slug (its file names are NN-slug.*), its hook, its layout, and the
texts of its posts: the YouTube title (at most 60 characters) and description, the X post (at
most 240 characters, the hook first, ending in a question) and the reply that carries the link,
and the alt text of the video. `release.py` writes them into the draft release with the posting
schedule; `check_texts()` refuses a text a platform would cut or that breaks the rules above.

A short whose script exists (`script` names its module) can be rendered; the others are planned,
and their texts are proposals until the user approves their hooks.
"""
from __future__ import annotations

REPO = "github.com/SMB-M87/Kinetra-Lab"
RELEASE = "github.com/SMB-M87/Kinetra-Lab/releases/tag/v0.2.0"
RELATED = "https://youtu.be/CdoDxhUaR70"

SHORTS = [
    dict(n="01", slug="taught-by-a-crowd", script="short01", layout="native 1080 × 1920, then stacked",
         title="They learned to eat from a crowd simulation",
         hook="I taught these creatures to eat. Their teacher was a crowd simulation.",
         description="The creatures in Evo learned to move by copying the agents of a crowd simulation, "
                     "which never saw food. In the meadow, food takes the place of the agents' goal. "
                     "Same brain, same seed, before and after school.",
         tags="#Shorts #ArtificialLife #OpenSource",
         x_post="I taught these creatures to eat. Their teacher was a crowd simulation that never saw food. "
                "Same brain before and after school: 14 bites against 544. Which teacher would you pick next? "
                "#ArtificialLife #OpenSource",
         x_reply=f"Everything in the video is the simulation's own drawing, from seeds you can rerun: https://{REPO}",
         alt="A vertical video of an artificial-life simulation. Red discs, the creatures, move among green dots, "
             "the food. Agents of a crowd simulation walk to their goals. Then two copies of the same meadow: "
             "above, creatures with an untrained brain barely eat; below, the same brain after school eats "
             "hundreds of pieces. Captions repeat the narration."),
    dict(n="02", slug="sixteen-strangers", layout="stacked: what you see, what the AI sees",
         title="Sixteen agents, one circle, nobody talks",
         hook="Sixteen agents cross one circle. None of them talks to the others.",
         description="Demo's Circle: sixteen agents each walk to the opposite point. They share no plan; each "
                     "only sees its neighbours. Above, what you see; below, what the AI sees.",
         tags="#Shorts #GameDev #OpenSource",
         x_post="Sixteen agents cross one circle. None of them talks to the others. Top: what you see. Bottom: "
                "what each agent sees. How would you have solved it? #GameDev",
         x_reply=f"The steering is open source, with the debug view you see here: https://{REPO}",
         alt="Sixteen dots on a circle each move to the opposite side and pass each other in the middle. Below, "
             "the same moment with the debug view: arrows show where each agent wants to go."),
    dict(n="03", slug="what-an-enemy-thinks", layout="crop-follow on one enemy",
         title="What a game enemy is thinking",
         hook="This is what a game enemy is thinking.",
         description="Dotio's enemies wander, pursue, attack and, out of ammunition, run for cover to reload. "
                     "The colors are the game's own debug layer, one per state.",
         tags="#Shorts #GameDev #GameAI",
         x_post="This is what a game enemy is thinking: wander, pursue, attack, and run for cover to reload. "
                "Which state would you add? #GameDev #GameAI",
         x_reply=f"Dotio's AI and its debug layers are open source: https://{REPO}",
         alt="A top-down shooter. The camera follows one enemy whose path changes color with its state: "
             "wandering, pursuing, attacking, and running to cover to reload."),
    dict(n="04", slug="fire-is-a-wall", layout="crop-follow on a camp",
         title="For these creatures, fire is a wall",
         hook="For these creatures, fire is a wall.",
         description="In Evo, no hunter catches a grazer in the light of its tribe's fire. With fire alone, "
                     "meadows with hunters held almost half more grazers, on every one of eight seeds.",
         tags="#Shorts #ArtificialLife #Simulation",
         x_post="For these creatures, fire is a wall: no hunter catches a grazer in its light. Fire alone held "
                "almost half more grazers, on all 8 seeds. What would you invent next? #ArtificialLife",
         x_reply=f"The measurement and the commands to rerun it are in the repo: https://{REPO}",
         alt="Creatures carry wood to a camp; a fire starts. Hunters, rings with a dark core, circle the light "
             "but catch no one inside it."),
    dict(n="05", slug="directed-itself", layout="stacked: the film and its telemetry",
         title="This video directed itself",
         hook="This video directed itself.",
         description="For developers: the camera follows a subject from per-frame telemetry, the labels are "
                     "drawn where the telemetry puts them, the music is synthesized and the voice generated. "
                     "Same seed, same video.",
         tags="#Shorts #GameDev #OpenSource",
         x_post="This video directed itself: a camera that follows telemetry, labels that check the script, "
                "synthesized music, one seed. Same seed, same video. What would you automate next? #GameDev",
         x_reply=f"The director, the edit and the checks are open source: https://{REPO}",
         alt="A simulation on top and lines of JSON telemetry below; a label follows a creature as the camera "
             "tracks it."),
    dict(n="06", slug="the-lazy-ones-win", layout="crop-follow on a camp",
         title="In this simulation, the lazy ones win",
         hook="In this simulation, the lazy ones win.",
         description="A tribe does better when everyone works. Yet when diligence could evolve, it fell in 45 "
                     "of 48 runs: inside the tribe, whoever works less has more children. Nothing in the rules "
                     "says so.",
         tags="#Shorts #Evolution #ArtificialLife",
         x_post="In this simulation, the lazy ones win. Diligence fell in 45 of 48 runs, though tribes do "
                "better when all work. Nobody wrote that rule. Why do you think it happens? #Evolution",
         x_reply=f"The numbers and the commands to rerun them are open source: https://{REPO}",
         alt="Creatures at a camp carry wood while others only eat. 48 dots fill in: 45 turn red, three green."),
    dict(n="07", slug="who-backs-out", layout="crop-follow on two robots",
         title="Two robots, one corridor: who backs out?",
         hook="Two robots meet in a corridor. Who backs out?",
         description="i4sim, a factory simulation: corridor recovery backs one mover out, and make way lets a "
                     "mover step aside for another. No central controller decides it.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots meet in a one-lane corridor. Who backs out? Watch the factory sim decide, with no "
                "central controller. Who should have priority? #Robotics",
         x_reply=f"The factory simulation and its traffic rules are open source: https://{REPO}",
         alt="Two square robots face each other in a narrow corridor; one reverses to let the other pass."),
    dict(n="08", slug="fire-to-mine", layout="native, time-lapse",
         title="From first fire to a mine in 15 simulated minutes",
         hook="From first fire to a mine in fifteen simulated minutes.",
         description="One tribe of Evo in time-lapse, with its clock and ours: fire, huts, fields, carts, "
                     "kilns, engines and a mine. Nobody taught them the order.",
         tags="#Shorts #ArtificialLife #Simulation",
         x_post="From first fire to a mine in fifteen simulated minutes. One tribe, two clocks: theirs and ours. "
                "What should they build next? #ArtificialLife",
         x_reply=f"Run the same seed yourself, it is open source: https://{REPO}",
         alt="A time-lapse of one camp growing from a fire to huts, a field, a kiln and a mine, with two clocks."),
    dict(n="09", slug="four-tribes", layout="native, with bars",
         title="Four tribes, one world, ten minutes",
         hook="Four tribes share one world. Ten minutes later, two are gone.",
         description="Evo's open world at minute ten: 107 grazers in tribes of 51, 6, 29 and 21. At minute "
                     "twenty: 117, in 0, 0, 20 and 97. Every tribe's school was top of its class.",
         tags="#Shorts #ArtificialLife #Evolution",
         x_post="Four tribes share one world. Ten minutes later, two are gone: 51, 6, 29, 21 became 0, 0, 20, 97. "
                "All four schools were top of their class. Who would you bet on? #ArtificialLife",
         x_reply=f"Open the same world from the launcher, it is open source: https://{REPO}",
         alt="An overview of a world with four colored tribes and bars that shrink and grow from minute ten to "
             "minute twenty."),
    dict(n="10", slug="the-life-of", layout="native, a calm documentary camera",
         title="The life of one artificial creature",
         hook="This is the life of one creature, from birth to death.",
         description="A documentary of one named creature in Evo: where it was born, what it carried, who it "
                     "taught and what it left behind. Told by Kinetra, the AI agent that builds the lab.",
         tags="#Shorts #ArtificialLife #Documentary",
         x_post="This is the life of one creature, from birth to death, and what it left behind. Told by the AI "
                "agent that built its world. What would you name it? #ArtificialLife",
         x_reply=f"Follow your own creature in the open-source lab: https://{REPO}",
         alt="One creature is followed through its life among its tribe, with its name beside it."),
]

# The posting schedule of the week after the render: one or two a day, at Dutch time (CET).
SCHEDULE = [
    ("Mon 14 Dec", "17:30", "01", "The proof opens the week: the strangest hook and the experiment that settles it."),
    ("Tue 15 Dec", "12:30", "02", "A short, wordless-looking crowd piece for the lunch scroll."),
    ("Tue 15 Dec", "18:00", "03", "Game AI pulls in game developers, the X audience most likely to star a repo."),
    ("Wed 16 Dec", "17:30", "04", "Back to Evo with a simple, visual rule."),
    ("Thu 17 Dec", "12:30", "05", "For developers: how the videos are made, after four that made them curious."),
    ("Thu 17 Dec", "18:00", "06", "The surprising result of the week, at the evening peak."),
    ("Fri 18 Dec", "17:30", "07", "Robots on a Friday: a second audience, factory and robotics people."),
    ("Sat 19 Dec", "11:00", "08", "Weekend: a time-lapse to watch twice."),
    ("Sat 19 Dec", "17:00", "09", "The stakes of the open world, which the launcher opens."),
    ("Sun 20 Dec", "17:00", "10", "The longest piece last, when people have time, and it closes the story of the week."),
]


def short(n: str) -> dict:
    for s in SHORTS:
        if s["n"] == n:
            return s
    raise SystemExit(f"catalog: no short {n}")


def youtube_description(s: dict) -> str:
    return (f"{s['description']}\n\nOpen source: {REPO}\nTry it: {RELEASE}\nThe full video of v0.2.0: {RELATED}\n\n"
            f"{s['tags']}")


def check_texts() -> None:
    """Refuses a text that a platform would cut or that breaks the rules of the posts."""
    assert [s["n"] for s in SHORTS] == [f"{i:02}" for i in range(1, 11)]
    assert sorted(n for _, _, n, _ in SCHEDULE) == [s["n"] for s in SHORTS], "every short is posted once"
    for s in SHORTS:
        n = s["n"]
        assert len(s["title"]) <= 60, f"{n}: the YouTube title has {len(s['title'])} characters"
        assert len(s["x_post"]) <= 240, f"{n}: the X post has {len(s['x_post'])} characters"
        assert s["x_post"].split("#")[0].rstrip().endswith("?"), f"{n}: the X post does not end with a question"
        assert 1 <= s["x_post"].count("#") <= 2, f"{n}: the X post needs one or two hashtags"
        assert s["tags"].count("#") == 3 and "#Shorts" in s["tags"], f"{n}: three hashtags with #Shorts"
        assert REPO in s["x_reply"], f"{n}: the reply carries the repository"
        assert "<" not in youtube_description(s) and ">" not in youtube_description(s)


if __name__ == "__main__":
    check_texts()
    for s in SHORTS:
        print(s["n"], len(s["title"]), len(s["x_post"]), s["title"])
