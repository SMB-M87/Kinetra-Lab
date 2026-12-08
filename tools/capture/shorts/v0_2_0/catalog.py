"""The shorts of v0.2.0 and the texts the user posts with them: ten in week 1, then in weeks 2 and
3 an explainer or a comparison of every showcase of Demo and i4sim, the comparisons in two series
(*Guess which one is my old code* and *I deleted one rule*).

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
    dict(n="02", slug="sixteen-strangers", layout="panel: Demo's Circle in its debug view, cropped to the circle",
         title="Sixteen agents, one circle, nobody talks",
         hook="Sixteen agents cross one circle. None of them talks to the others.",
         description="Demo's Circle: sixteen agents each head straight for the opposite point. Nobody sends a "
                     "message: each takes half of every dodge with its neighbours, and a small preference to pass "
                     "on the right turns the jam into a spiral.",
         tags="#Shorts #GameDev #OpenSource",
         x_post="Sixteen agents cross one circle. None of them talks to the others: each takes half of every "
                "dodge, and one small rule makes the spiral. How would you have solved it? #GameDev",
         x_reply=f"The steering is open source, with the debug view you see here: https://{REPO}",
         alt="Sixteen dots on a circle, each with a line to the opposite side, move inward, wind into a spiral "
             "in the middle and come out on the far side."),
    dict(n="03", slug="what-an-enemy-thinks", layout="panel: Dotio's debug clip, cropped to the enemies",
         title="What a game enemy is thinking",
         hook="This is what a game enemy is thinking.",
         description="Dotio's enemies wander, pursue, attack and, out of ammunition, run for cover to reload. "
                     "The word above each enemy is its state, from the game's own debug view.",
         tags="#Shorts #GameDev #GameAI",
         x_post="This is what a game enemy is thinking: wander, pursue, attack, and run for cover to reload. "
                "Which state would you add? #GameDev #GameAI",
         x_reply=f"Dotio's AI and its debug layers are open source: https://{REPO}",
         alt="A top-down maze shooter in its debug view: each enemy has its state written above it, such as "
             "wander, attack, pursue or recover, and a pursuing enemy draws its route to the player."),
    dict(n="04", slug="fire-is-a-wall", layout="native, on a camp",
         title="For these creatures, fire is a wall",
         hook="For these creatures, fire is a wall.",
         description="In Evo, no hunter catches a grazer in the light of its tribe's fire. With fire alone, "
                     "meadows with hunters held almost half more grazers, on every one of eight seeds.",
         tags="#Shorts #ArtificialLife #Simulation",
         x_post="For these creatures, fire is a wall: no hunter catches a grazer in its light. Fire alone held "
                "almost half more grazers, on all 8 seeds. What would you invent next? #ArtificialLife",
         x_reply=f"The measurement and the commands to rerun it are in the repo: https://{REPO}",
         alt="Grazers around a camp fire; a ring marks how far its light reaches. Hunters, marked in red, move "
             "around outside it. Bars compare 56 grazers without fire to 82 with it."),
    dict(n="05", slug="directed-itself", layout="native, with its telemetry line",
         title="This video directed itself",
         hook="This video directed itself.",
         description="For developers: the camera follows a subject from per-frame telemetry, the labels are "
                     "drawn where the telemetry puts them, the music is synthesized and the voice generated. "
                     "Same seed, same video.",
         tags="#Shorts #GameDev #OpenSource",
         x_post="This video directed itself: a camera that follows telemetry, labels drawn where it says, "
                "synthesized music. Filmed twice: the same telemetry, line for line. What would you automate? "
                "#GameDev",
         x_reply=f"The director, the edit and the checks are open source: https://{REPO}",
         alt="A creature followed by the camera, with this frame's line of JSON telemetry above it and a "
             "thread from its position in the line to the creature."),
    dict(n="06", slug="the-lazy-ones-win", layout="native, on a carrier",
         title="In this simulation, the lazy ones win",
         hook="In this simulation, the lazy ones win.",
         description="A tribe does better when everyone works. Yet when diligence could evolve, it fell in 45 "
                     "of 48 runs: a fire shelters and a field feeds whoever comes, so whoever carries less has the "
                     "same shelter and more time to eat. Nothing in the rules says so.",
         tags="#Shorts #Evolution #ArtificialLife",
         x_post="In this simulation, the lazy ones win. Diligence fell in 45 of 48 runs, though tribes do "
                "better when all work. Nobody wrote that rule. Why do you think it happens? #Evolution",
         x_reply=f"The numbers and the commands to rerun them are open source: https://{REPO}",
         alt="A grazer carries wood home to its camp among others. Bars compare 110 grazers in diligent "
             "meadows to 78 in lazy ones, and 45 runs where diligence fell to 3 where it did not."),
    dict(n="07", slug="who-backs-out", layout="panel: i4sim's Corridor retreat showcase",
         title="Two robots, one corridor: who backs out?",
         hook="Two robots meet in a corridor. Who backs out?",
         description="i4sim, a factory simulation: corridor recovery backs one mover out, and make way lets a "
                     "mover step aside for another. A fixed rule decides: the shortest safe way out wins, and "
                     "an ID breaks a tie.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots meet in a one-lane corridor. Who backs out? The shortest safe way out wins, and a "
                "tie goes by ID number. Who should have priority? #Robotics",
         x_reply=f"The factory simulation and its traffic rules are open source: https://{REPO}",
         alt="Two square robots face each other in a narrow corridor; one reverses to let the other pass."),
    dict(n="08", slug="fire-to-mine", layout="native, time-lapse",
         title="From first fire to a mine in 15 simulated minutes",
         hook="From first fire to a mine in fifteen simulated minutes.",
         description="One tribe of Evo in time-lapse, with its clock and ours: fire, huts, fields, carts, "
                     "kilns, engines and a mine. The order is in the rules; when they find each craft is theirs.",
         tags="#Shorts #ArtificialLife #Simulation",
         x_post="From first fire to a mine in fifteen simulated minutes. One tribe, two clocks: theirs and ours. "
                "What should they build next? #ArtificialLife",
         x_reply=f"Run the same seed yourself, it is open source: https://{REPO}",
         alt="A time-lapse of a tribe's camps growing from a fire to huts, fields, kilns and a mine, with the "
             "ladder of crafts lighting up and two clocks, theirs and ours."),
    dict(n="09", slug="four-tribes", layout="native, with bars",
         title="Four tribes, one world, ten minutes",
         hook="Four tribes share one world. Ten minutes later, two are gone.",
         description="Evo's open world at minute ten: 107 grazers in tribes of 51, 6, 29 and 21. At minute "
                     "twenty: 117, in 0, 0, 21 and 96. Every tribe's school was top of its class.",
         tags="#Shorts #ArtificialLife #Evolution",
         x_post="Four tribes share one world. Ten minutes later, two are gone: 51, 6, 29, 21 became 0, 0, 21, 96. "
                "All four schools were top of their class. Who would you bet on? #ArtificialLife",
         x_reply=f"Open the same world from the launcher, it is open source: https://{REPO}",
         alt="An overview of a world with four colored tribes and bars that shrink and grow from minute ten to "
             "minute twenty."),
    dict(n="10", slug="the-life-of", layout="native, a calm documentary camera",
         title="The life of one artificial creature",
         hook="This is the life of one creature, from birth to death.",
         description="A documentary of one founder in Evo, number ten, in real time: its child, the piece of "
                     "wood it carried home, its death at ninety seconds of age, and the first fire its tribe lit "
                     "eleven seconds later. Told by Kinetra, the AI agent that builds the lab.",
         tags="#Shorts #ArtificialLife #Documentary",
         x_post="This is the life of one creature, from birth to death: ninety seconds, one child, one piece of "
                "wood. Its tribe lit its first fire eleven seconds later. What would you have done? #ArtificialLife",
         x_reply=f"Follow your own creature in the open-source lab: https://{REPO}",
         alt="One creature, ringed, is followed through its life among its tribe, with its age, energy and "
             "children counted at the top; at the end a camp lights its first fire."),

    # Weeks 2 and 3: one explainer or comparison per showcase of Demo and i4sim. The comparisons
    # come in two series: "Guess which one is my old code" (Demo) and "I deleted one rule" (i4sim).
    dict(n="11", slug="i-broke-my-maze", layout="panel: Demo's Maze in its debug view",
         title="I built a maze for my agents. Then I broke it",
         hook="I built a maze for my agents. Then I broke it. On purpose.",
         description="Demo's Maze grows from one fixed seed: a depth-first maze in which every cell has exactly one "
                     "path to every other. Five extra openings add loops, so agents run into each other from both "
                     "sides and a blocked corridor has a way around.",
         tags="#Shorts #GameDev #Pathfinding",
         x_post="I built a maze for my agents. Then I knocked out five walls, on purpose: now they meet from both "
                "sides, and a blocked corridor has a way around. Would you have left the walls in? #GameDev",
         x_reply=f"The maze, the routes and the steering are open source: https://{REPO}",
         alt="A top-down maze with six round agents, each with a blue line for its planned route; the routes cross "
             "and the agents dodge each other in the corridors."),
    dict(n="12", slug="one-click", layout="panel: Demo's Maze, the player's route",
         title="I clicked once. That's all the help it gets",
         hook="I clicked once. That's all the help it gets.",
         description="In Demo's Maze one click on a far cell gives the player, the green box, a route through every "
                     "turn of the maze. It walks it past the six agents that shuttle through the same corridors, "
                     "and stands on the clicked cell 32 seconds later.",
         tags="#Shorts #GameDev #Pathfinding",
         x_post="I clicked once. That's all the help it gets: the green line is the route it planned, past six "
                "agents on their own. 32 seconds later it's there. Where would you send it next? #GameDev",
         x_reply=f"Click your own route through the maze, it is open source: https://{REPO}",
         alt="A maze seen from above. A green box follows a green route line from one corner to the far side, "
             "passing round agents that move along blue route lines."),
    dict(n="13", slug="one-door", layout="panel: Demo's Doorway in its debug view",
         title="Two groups, one door, and no traffic light",
         hook="Two groups. One door. And I didn't give them a traffic light.",
         description="Demo's Doorway: three agents on each side of a wall set off at once through one opening. "
                     "Each takes half of every dodge and trusts the agent it meets to take the other half; when all "
                     "six have arrived they turn around together and go again.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Two groups, one door, and I didn't give them a traffic light. Each agent takes half of every dodge "
                "and trusts the other to take the rest. Would you have put in a traffic light? #GameDev",
         x_reply=f"The avoidance is open source, with this debug view: https://{REPO}",
         alt="Two groups of three round agents pass through one opening in a wall in opposite directions, their "
             "route lines crossing in the door."),
    dict(n="14", slug="guess-the-door", layout="stacked: Doorway, A and B, old code below",
         title="One of these runs my old code. Guess which",
         hook="One of these runs my old code. Guess which.",
         description="Guess which one is my old code: the same door, the same six agents, the same start. Only the "
                     "steering differs. The answer comes halfway: the old code's forces push agents apart, and "
                     "nobody shares the dodge. Over thirty seeds of every showcase it bumped four times as often.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="One of these runs my old code. Same door, same six agents, same start; only the steering differs. "
                "Watch the door. A or B? #GameDev",
         x_reply=f"Both steerings are in the open-source lab, one switch apart: https://{REPO}",
         alt="Two copies of the same doorway scene, labelled A and B, stacked. In one, agents slip through the "
             "door; in the other, they jostle. A label then reveals the lower one as the old code."),
    dict(n="15", slug="guess-the-corridor", layout="stacked: Corridor, A and B, old code above",
         title="Two groups, one corridor. Which one is my old code?",
         hook="Two groups meet in a corridor. One of these runs my old code.",
         description="Guess which one is my old code: twelve agents swap ends through a corridor. One side slips "
                     "past; the other pushes head-on until it squeezes through. The pink rings of the aids layer "
                     "mark every encounter.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Two groups meet in a corridor. One side slips past, the other side... negotiates. One of them runs "
                "my old code. A or B? #GameDev",
         x_reply=f"Switch AVOIDANCE yourself in the open-source lab: https://{REPO}",
         alt="Two copies of a corridor with two groups of six agents, stacked and labelled A and B. In the upper "
             "one the groups push head-on; in the lower they slip past. Pink rings mark encounters."),
    dict(n="16", slug="guess-the-straggler", layout="stacked: Crossing, A and B, old code below",
         title="Two groups cross. One leaves somebody behind",
         hook="Two groups cross. One of them leaves somebody behind. Which one is my old code?",
         description="Guess which one is my old code: two groups of six cross at right angles. Count them as they "
                     "arrive: in one, an agent is pushed onto the corner of a block and has to find its own way "
                     "round. The grey trails show the detour.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Two groups cross. One of them leaves somebody behind on a corner. Count them as they arrive. Which "
                "one is my old code? #GameDev",
         x_reply=f"Both steerings are in the open-source lab, one switch apart: https://{REPO}",
         alt="Two copies of a crossing between blocks, stacked and labelled A and B. In the lower one an agent is "
             "pushed onto a block's corner and arrives late; grey trails show where each agent has been."),
    dict(n="17", slug="spiral-or-knot", layout="stacked: Circle, A and B, old code above",
         title="Sixteen agents, one circle: spiral or knot?",
         hook="Sixteen agents cross one circle. One of these is my old code.",
         description="Guess which one is my old code: sixteen agents head for the far side of a circle, through the "
                     "middle, at once. One crowd turns into a spiral, the other into a knot. The spiral comes from "
                     "one small habit: everyone keeps a little to the right.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Sixteen agents cross one circle, twice. One turns into a spiral, the other into a knot. One of them "
                "runs my old code. Spiral or knot: which one would you ship? #GameDev",
         x_reply=f"The circle and both steerings are open source: https://{REPO}",
         alt="Two copies of sixteen agents crossing a circle, stacked and labelled A and B. In the upper they "
             "bunch up in the middle; in the lower they wind into a spiral."),
    dict(n="18", slug="one-narrow-exit", layout="panel: Demo's Bottleneck in its debug view",
         title="Sixteen agents, one room, one very narrow exit",
         hook="Sixteen agents. One room. One very narrow way out.",
         description="Demo's Bottleneck: the exit is 2.4 units wide and each agent 0.9 units across, so two fit "
                     "side by side and three never do. Sixteen agents funnel through, find their places on the far "
                     "side, and come back. Nobody is in charge of the queue.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Sixteen agents, one room, one very narrow way out: two fit side by side, three don't. Nobody is in "
                "charge of the queue. Wider door, or fewer agents: what would you change? #GameDev",
         x_reply=f"The scene and its steering are open source: https://{REPO}",
         alt="A room full of round agents with one narrow exit; they funnel through it two at a time, gather on "
             "the far side and come back."),
    dict(n="19", slug="guess-the-exit", layout="stacked: Bottleneck, A and B, old code below",
         title="One exit, two crowds. Which one is my old code?",
         hook="Sixteen agents, one narrow exit. Guess which crowd runs my old code.",
         description="Guess which one is my old code: the same room, the same exit, the same start. One crowd "
                     "funnels out two by two; the other presses against the door. The old code's forces push "
                     "agents apart, and they pile up.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Sixteen agents, one narrow exit. One crowd funnels out two by two, the other presses against the "
                "door. Guess which one runs my old code? #GameDev",
         x_reply=f"Both steerings are in the open-source lab, one switch apart: https://{REPO}",
         alt="Two copies of a room with one narrow exit, stacked and labelled A and B. In the upper the crowd "
             "funnels out; in the lower it piles up at the door."),
    dict(n="20", slug="how-often-they-bump", layout="panel: Demo's Chaos in its debug view",
         title="Forty strangers, one room: how often do they bump?",
         hook="Forty strangers cross one room. How often do they bump into each other?",
         description="Demo's Chaos, measured: a minute on thirty seeds, every touch between two agents counted. "
                     "About one and a half a minute. A tuning search cut the worst seed from five touches to two; "
                     "the goal is zero.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Forty strangers cross one room. I counted every touch between two of them, on 30 seeds: about one "
                "and a half a minute. The goal is zero. One bump a minute: fine, or not fine? #GameDev",
         x_reply=f"The experiment and its numbers are in the open-source lab: https://{REPO}",
         alt="Forty round agents cross a room with five pillars in all directions, their route lines crossing, "
             "with labels for the measurement."),
    dict(n="21", slug="two-fleets", layout="panel: Demo's Fleet in its debug view",
         title="Two fleets, one track, opposite directions",
         hook="Two fleets. One track. Opposite directions.",
         description="Demo's Fleet: two arrows of six agents go round one oval and meet head-on twice a lap. Each "
                     "agent follows a slot beside a moving lure, with the slot's speed plus a pull back to its "
                     "place, so the fleets give way and close ranks behind.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Two fleets, one track, opposite directions. Twice a lap they meet head-on: they give way, and close "
                "ranks behind like nothing happened. Which fleet should have right of way? #GameDev",
         x_reply=f"The formations and their steering are open source: https://{REPO}",
         alt="Two arrow-shaped formations of agents travel an oval track in opposite directions, pass through "
             "each other and re-form."),
    dict(n="22", slug="guess-the-fleet", layout="stacked: Fleet, A and B, old code above",
         title="Two fleets meet head-on. One falls apart",
         hook="Two fleets meet head-on. One of them falls apart. Which one is my old code?",
         description="Guess which one is my old code: the same fleets, the same lap, the same start. Where they "
                     "meet, one pair of arrows scatters: the old code chases one point after another instead of "
                     "tracking its slot. Over thirty seeds it kept its agents more than twice as far from their "
                     "places.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Two fleets meet head-on. One of them falls apart. Watch the arrows where they meet. Which one is my "
                "old code? #GameDev",
         x_reply=f"Both steerings are in the open-source lab, one switch apart: https://{REPO}",
         alt="Two copies of two arrow formations meeting on an oval, stacked and labelled A and B. In the upper "
             "the arrows scatter; in the lower they bend and close again."),
    dict(n="23", slug="ball-or-comet", layout="stacked: Swarm, A and B, old code below",
         title="Thirty agents chase one lure: ball or comet?",
         hook="Thirty agents chase one lure. One swarm runs my old code. Guess which.",
         description="Guess which one is my old code: a lure runs a figure eight with a pillar where it crosses. "
                     "One swarm stays a ball; the other grows a tail, because the old code chases one point after "
                     "another instead of tracking its place.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Thirty agents chase one lure round a figure eight. One swarm stays a ball, the other grows a tail. "
                "One of them runs my old code. Ball or comet: which looks more alive? #GameDev",
         x_reply=f"The swarm and both steerings are open source: https://{REPO}",
         alt="Two copies of a swarm following a lure on a figure eight, stacked and labelled A and B. The upper "
             "swarm stays compact; the lower strings out behind the lure."),
    dict(n="24", slug="one-parking-lot", layout="panel: Demo's Rally in its debug view",
         title="Forty agents, six pillars, one parking lot",
         hook="Forty agents, six pillars, and they all want the same spot.",
         description="Demo's Rally: forty agents cross between six pillars to a block of slots and go home again. "
                     "Today each plans its own route. In an experiment they share one flow field instead: routes "
                     "planned fell by two thirds, and touches almost to zero.",
         tags="#Shorts #GameDev #Pathfinding",
         x_post="Forty agents, six pillars, and they all want the same spot. Forty routes, or one shared flow "
                "field? In my experiment the field cut route planning by two thirds. Which would you pick? #GameDev",
         x_reply=f"The experiment and the flow fields are open source: https://{REPO}",
         alt="Forty agents with route lines cross between six pillars to a block of parking slots and back."),
    dict(n="25", slug="guess-the-parking", layout="stacked: Rally, A and B, old code above",
         title="Forty agents try to park. One crowd can't",
         hook="Forty agents try to park. One crowd runs my old code.",
         description="Guess which one is my old code: the same pillars, the same slots, the same start. One block "
                     "fills up and stands still; the other never settles, because the old code's forces keep "
                     "pushing agents out of their places. Over thirty seeds it bumped four times as often.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Forty agents try to park. One block fills up and stands still. The other one... doesn't. One of "
                "them runs my old code. Ever parked like that? #GameDev",
         x_reply=f"Both steerings are in the open-source lab, one switch apart: https://{REPO}",
         alt="Two copies of forty agents parking in a block of slots between pillars, stacked and labelled A and "
             "B. The lower block settles; the upper keeps shifting."),
    dict(n="26", slug="who-waits", layout="panel: i4sim's Junction crossing showcase",
         title="Two robots, one crossing: somebody has to wait",
         hook="Two robots, one crossing. Somebody has to wait.",
         description="i4sim, a factory simulation: two movers head for a crossing one cell wide. The crossing is a "
                     "gate, first come, first served, and only if the exit on the far side is free. The other "
                     "waits at a stop line until the first has passed.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots, one crossing one cell wide. Somebody has to wait: first come, first served, and only "
                "with a free exit. No honking. Fair, or too simple for a factory? #Robotics",
         x_reply=f"The factory simulation and its traffic rules are open source: https://{REPO}",
         alt="Two rectangular robots approach a one-cell crossing from different sides; one waits at a stop line "
             "while the other crosses."),
    dict(n="27", slug="deleted-the-gate", layout="stacked: Junction crossing, rule on and off",
         title="I deleted one rule from my factory. Just one",
         hook="I deleted one rule from my factory. Just one.",
         description="I deleted one rule: above, the crossing as it ships; below, the same robots from the same "
                     "start without junction traffic. They both drive in, and that's it. The safety stop keeps them "
                     "from touching, the pink frames show each one watching the other, and the counter runs.",
         tags="#Shorts #Robotics #Simulation",
         x_post="I deleted one rule from my factory. Just one. Now two robots drive into the same crossing, and "
                "stay there. Forever. Which rule should I delete next? #Robotics",
         x_reply=f"Delete it yourself: every traffic rule is a switch in the open-source factory: https://{REPO}",
         alt="Two copies of a crossing with two robots, stacked. Above, one waits and the other crosses; below, "
             "both stand in the crossing while a red counter labelled STUCK keeps running."),
    dict(n="28", slug="one-lane", layout="panel: i4sim's Corridor passing showcase",
         title="A corridor one robot wide, traffic from both ends",
         hook="A corridor exactly one robot wide. And traffic from both ends.",
         description="i4sim's Corridor passing: the corridor is one zone, held by one mover. The other waits in the "
                     "room outside, far enough back to leave the exit free, and goes in only when the first is "
                     "fully out.",
         tags="#Shorts #Robotics #Simulation",
         x_post="A corridor exactly one robot wide, and traffic from both ends. One holds it, the other waits with "
                "the exit kept free. Very British. And when a third robot shows up? #Robotics",
         x_reply=f"The factory simulation and its traffic rules are open source: https://{REPO}",
         alt="Two robots approach a one-lane corridor from opposite rooms; one drives through while the other "
             "waits back, then it takes its turn."),
    dict(n="29", slug="deleted-the-turns", layout="stacked: Corridor passing, rule on and off",
         title="One lane, two robots, and I deleted the rule",
         hook="One lane. Two robots. I deleted the rule that says who goes first.",
         description="I deleted one rule: without corridor traffic both robots drive in at once and meet nose to "
                     "nose in the middle. Neither backs out; nobody told them to. Above, with the rule, they have "
                     "long since swapped ends.",
         tags="#Shorts #Robotics #Simulation",
         x_post="One lane, two robots. I deleted the rule that says who goes first. They meet nose to nose, and "
                "neither backs out. Nobody told them to. So who should back up? #Robotics",
         x_reply=f"Delete it yourself: every traffic rule is a switch in the open-source factory: https://{REPO}",
         alt="Two copies of a one-lane corridor, stacked. Above, two robots take turns; below, they stand nose to "
             "nose in the middle while a red counter labelled STUCK runs."),
    dict(n="30", slug="nobody-backs-out", layout="stacked: Corridor retreat, rule on and off",
         title="Two robots nose to nose. Who backs out?",
         hook="Two robots, nose to nose, in a corridor one robot wide. Who backs out?",
         description="The sequel to short 07: the same two robots, nose to nose in a corridor one robot wide. Above, "
                     "one reverses to its room after six tenths of a second stuck; below, I deleted the rule, and "
                     "nothing happens for the rest of the clip.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots, nose to nose, in a corridor one robot wide. Top: one backs out. Bottom: I deleted that "
                "rule. The counter is still running. Should robots negotiate, or just follow a rule? #Robotics",
         x_reply=f"The retreat rule and the factory are open source: https://{REPO}",
         alt="Two copies of a corridor with two robots facing each other, stacked. Above, one reverses out; below, "
             "both stay while a red counter labelled STUCK runs."),
    dict(n="31", slug="agree-on-sides", layout="panel: i4sim's Predictive passing showcase",
         title="Two robots on a collision course agree on sides",
         hook="Two robots on a collision course. They sort it out before they meet.",
         description="i4sim's Predictive passing: two movers drive straight at each other across an open floor. "
                     "Early on they are paired, each gets a lane on its own side, checked against the walls and "
                     "everyone else; they pass, and only then head on to their goals.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots on a collision course sort it out before they meet: a lane each, checked first, then "
                "they pass. Very civilised. Should robots just drive on the right, like we do? #Robotics",
         x_reply=f"The passing planner is open source: https://{REPO}",
         alt="Two robots drive head-on across an open floor, shift onto parallel lanes well before meeting, pass "
             "and continue."),
    dict(n="32", slug="deleted-the-plan", layout="stacked: Predictive passing, rule on and off",
         title="Same collision course, one rule deleted",
         hook="Same robots, same collision course. I deleted one rule from the bottom pair.",
         description="I deleted one rule: without predictive passing two robots drive nose to nose, brake and "
                     "squeeze past. Above, they pick their sides early on lanes they checked first. On an open "
                     "floor both get through; in a busy factory, that brake is where jams begin.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Same robots, same collision course. Bottom: I deleted one rule. Nose to nose. Brake. Squeeze past. "
                "Top: they just pass. Plan ahead, or trust your reflexes? #Robotics",
         x_reply=f"Delete it yourself: every traffic rule is a switch in the open-source factory: https://{REPO}",
         alt="Two copies of two robots on a head-on course, stacked. Above, they shift lanes early and pass; below, "
             "they brake in front of each other and squeeze past."),
    dict(n="33", slug="no-map", layout="panel: i4sim's H crossing showcase",
         title="Four robots swap corners. None plans a route",
         hook="Four robots swap corners. Not one of them plans a route.",
         description="i4sim's H crossing, the floor of the original factory: four movers swap diagonal corners "
                     "through a bar two cells wide, without path planning. Each steers straight at its goal, slides "
                     "along walls and dodges the others. It works on an open floor; a dead end traps it.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Four robots swap corners through an H, and not one of them plans a route: steering alone. Works "
                "great on an open floor; put it in a dead end and it stays there. Maps, or reflexes? #Robotics",
         x_reply=f"The factory simulation is open source: https://{REPO}",
         alt="An H-shaped floor with four robots in its corners; they cross the middle bar diagonally to the "
             "opposite corners."),
    dict(n="34", slug="the-old-steering", layout="stacked: H crossing, Improved and Original",
         title="Same four robots, the steering it started with",
         hook="Same four robots. Below, the steering this factory started with.",
         description="i4sim's H crossing twice: above on Improved, its default; below on Original, priority "
                     "steering alone as in the reference it came from. Above they untangle and arrive; below, a "
                     "four-robot knot. Improved adds seek and avoid with exact rectangular clearance.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Same four robots. Above, my steering; below, the steering this factory started with: a four-robot "
                "knot. Robots aren't circles, who knew. Rewrite old code, or improve it step by step? #Robotics",
         x_reply=f"Both profiles are in the open-source factory: https://{REPO}",
         alt="Two copies of an H-shaped floor with four robots, stacked. Above, they cross the middle bar and "
             "arrive; below, they knot up in it."),
    dict(n="35", slug="make-way", layout="panel: i4sim's Make way showcase",
         title="A parked robot is in the way. Watch it move",
         hook="A robot is parked in the lane. Somebody needs to get past.",
         description="i4sim's Make way: a lane one cell wide, a parked mover in it, and another that needs to get "
                     "through. The stall detector notices; the parked one rolls into the side bay below, clears the "
                     "lane and parks again, on the way out and on the way back.",
         tags="#Shorts #Robotics #Simulation",
         x_post="A robot is parked in a lane one cell wide, and somebody needs to get past. So it rolls into a side "
                "bay, and parks again after. Should it move for anyone, or only for urgent loads? #Robotics",
         x_reply=f"The factory simulation and its make-way rule are open source: https://{REPO}",
         alt="A narrow lane with a parked robot; another robot approaches, the parked one moves into a bay below "
             "the lane, and returns after the other has passed."),
    dict(n="36", slug="deleted-make-way", layout="stacked: Make way, rule on and off",
         title="I deleted one rule. The parked robot stays",
         hook="I deleted one rule. Now the parked robot never moves. For anyone.",
         description="I deleted one rule: without make way the parked robot never moves, and the other waits "
                     "behind it in the lane, and waits. A robot without a goal stays parked; make way is the rule "
                     "that says parked is not the same as gone.",
         tags="#Shorts #Robotics #Simulation",
         x_post="I deleted one rule. Now the parked robot never moves, for anyone, and the other one waits. And "
                "waits. What else should a parked robot be allowed to do? #Robotics",
         x_reply=f"Delete it yourself: every traffic rule is a switch in the open-source factory: https://{REPO}",
         alt="Two copies of a narrow lane with a parked robot, stacked. Above, it moves aside into a bay; below, "
             "it stays and the other robot waits behind it while a red counter labelled STUCK runs."),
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
    # Weeks 2 and 3: two a day, at 12:30 and 18:00 (11:00 and 17:00 on holidays and weekends).
    # Robot conflicts drew the most views of week 1 (07), so the two series open with them: the
    # sequel to 07 first, then "I deleted one rule" and "Guess which one is my old code" by turns,
    # each with its explainer close by for the viewers it brings in.
    ("Mon 21 Dec", "12:30", "30", "The sequel to 07, week 1's most watched: the same two robots, and the rule deleted."),
    ("Mon 21 Dec", "18:00", "27", "Opens the series I deleted one rule, at the evening peak."),
    ("Tue 22 Dec", "12:30", "14", "Opens the series Guess which one is my old code: a question to answer in the comments."),
    ("Tue 22 Dec", "18:00", "29", "The second deleted rule: one lane, nose to nose."),
    ("Wed 23 Dec", "12:30", "26", "The crossing explained, for the viewers 27 brought in."),
    ("Wed 23 Dec", "18:00", "36", "The third deleted rule: the parked robot that never moves."),
    ("Thu 24 Dec", "12:30", "17", "Spiral or knot: the circle of 02, as a guess."),
    ("Thu 24 Dec", "18:00", "35", "Make way explained, the evening after its deleted rule."),
    ("Fri 25 Dec", "11:00", "23", "Christmas: the swarm, calm to watch, as a guess."),
    ("Fri 25 Dec", "17:00", "21", "The fleets explained, before their guess on New Year's Day."),
    ("Sat 26 Dec", "11:00", "11", "The maze at the weekend: the broken maze, then one click through it."),
    ("Sat 26 Dec", "17:00", "12", "One click, at the evening peak."),
    ("Sun 27 Dec", "11:00", "19", "A crowd everyone knows from a concert exit, as a guess."),
    ("Sun 27 Dec", "17:00", "18", "The exit explained, the same day."),
    ("Mon 28 Dec", "12:30", "28", "The one-lane corridor explained, after its deleted rule (29)."),
    ("Mon 28 Dec", "18:00", "15", "The corridor of Demo's crowds, as a guess."),
    ("Tue 29 Dec", "12:30", "32", "The fourth deleted rule: plan the pass, or brake."),
    ("Tue 29 Dec", "18:00", "31", "Predictive passing explained, the same day."),
    ("Wed 30 Dec", "12:30", "16", "The straggler, as a guess."),
    ("Wed 30 Dec", "18:00", "13", "The door of 14 explained, for those who guessed."),
    ("Thu 31 Dec", "12:30", "34", "Old year's day: the steering the factory started with."),
    ("Thu 31 Dec", "18:00", "33", "The H explained, the same day."),
    ("Fri 1 Jan", "11:00", "22", "New Year's Day: the fleets as a guess."),
    ("Fri 1 Jan", "17:00", "20", "Chaos and the count of its bumps: a number to argue about."),
    ("Sat 2 Jan", "11:00", "25", "The parking lot as a guess, closing the series."),
    ("Sat 2 Jan", "17:00", "24", "Rally and its flow field close the weeks.")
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
    assert [s["n"] for s in SHORTS] == [f"{i:02}" for i in range(1, len(SHORTS) + 1)]
    assert len({s["slug"] for s in SHORTS}) == len(SHORTS), "every slug names one short"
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
