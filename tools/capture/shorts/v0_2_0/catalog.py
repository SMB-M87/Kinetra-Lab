"""The shorts of v0.2.0 and the texts the user posts with them: ten in week 1, then an explainer
and a comparison of every showcase of Demo and i4sim in weeks 2 and 3.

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

    # Weeks 2 and 3: every showcase of Demo and i4sim, an explainer and a comparison of each.
    dict(n="11", slug="maze-with-loops", layout="panel: Demo's Maze in its debug view",
         title="A maze with loops on purpose",
         hook="Six agents cross a maze, and their routes keep running into each other. That's on purpose.",
         description="Demo's Maze grows from one fixed seed: a depth-first maze that links every cell by one path, "
                     "plus five openings that add loops, so agents meet from both sides and a blocked corridor has a "
                     "way around.",
         tags="#Shorts #GameDev #Pathfinding",
         x_post="Six agents cross a maze and their routes keep running into each other. That's on purpose: five "
                "extra openings add loops. Would you have built it with loops, or without? #GameDev #Pathfinding",
         x_reply=f"The maze, the routes and the steering are open source: https://{REPO}",
         alt="A top-down maze with six round agents, each with a blue line for its planned route; the routes cross "
             "and the agents dodge each other in the corridors."),
    dict(n="12", slug="one-click", layout="panel: Demo's Maze, the player's route",
         title="One click, one route through the whole maze",
         hook="One click, and the green box finds its way through the whole maze.",
         description="In Demo's Maze one click on a far cell gives the player a route through every turn of the "
                     "maze, drawn in green. It walks it past the six agents that shuttle through the same maze, and "
                     "stands on the clicked cell 32 seconds later.",
         tags="#Shorts #GameDev #Pathfinding",
         x_post="One click, and the green box finds its way through the whole maze: the green line is its route, past "
                "six agents on their own. What would you send it to find next? #GameDev #Pathfinding",
         x_reply=f"Click your own route through the maze, it is open source: https://{REPO}",
         alt="A maze seen from above. A green box follows a green route line from one corner to the far side, "
             "passing round agents that move along blue route lines."),
    dict(n="13", slug="one-door", layout="panel: Demo's Doorway in its debug view",
         title="Two groups, one door, no traffic light",
         hook="Two groups, one door, and no traffic light.",
         description="Demo's Doorway: three agents on each side of a wall set off at once through one opening. "
                     "Each takes half of every dodge with the agent it meets; when all have arrived they turn "
                     "together and go again.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Two groups, one door, and no traffic light: each agent takes half of every dodge and trusts the "
                "other to take the rest. Would you have put in a traffic light? #GameDev",
         x_reply=f"The avoidance is open source, with this debug view: https://{REPO}",
         alt="Two groups of three round agents pass through one opening in a wall in opposite directions, their "
             "routes drawn as blue lines."),
    dict(n="14", slug="door-old-steering", layout="stacked: Doorway, reciprocal avoidance above, legacy below",
         title="Same door, old steering: watch the bottom",
         hook="Same door, same agents, same start. The bottom one runs my old steering.",
         description="Demo's Doorway twice, from the same step: above with reciprocal avoidance, below with legacy "
                     "steering. Below, the agents jostle in the door and fall behind. Over 30 seeds of every "
                     "showcase, legacy steering touched more than four times as often and finished 37 % fewer trips.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Same door, same agents, same start. The bottom one runs my old steering, and jostles. Over 30 seeds: "
                "4x the touches, 37% fewer trips. Would you keep the old one for its character? #GameDev #GameAI",
         x_reply=f"Both steerings are in the open-source lab, one switch apart: https://{REPO}",
         alt="Two copies of the same doorway scene stacked. Above, agents pass smoothly through the opening; below, "
             "with the older steering, they bump and push in the door and arrive later."),
    dict(n="15", slug="one-corridor", layout="panel: Demo's Corridor in its debug view",
         title="Twelve agents, one corridor, both ends at once",
         hook="Twelve agents, one corridor, and both ends start at once.",
         description="Demo's Corridor: two groups of six swap ends through a corridor 7 units wide and 28 long. "
                     "Nobody decides who goes first; each dodges only the agents it meets. The showcase repeats on "
                     "its own.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Twelve agents, one corridor, both ends start at once, and nobody decides who goes first. How many "
                "agents could it take before it jams? #GameDev",
         x_reply=f"Try it with more agents in the open-source lab: https://{REPO}",
         alt="Two groups of six round agents enter a long corridor from opposite ends and pass through each other "
             "in the middle."),
    dict(n="16", slug="corridor-old-steering", layout="stacked: Corridor, reciprocal avoidance above, legacy below",
         title="Same corridor, old steering: head-on",
         hook="Same corridor, same twelve agents. The bottom one runs my old steering.",
         description="Demo's Corridor twice from the same step: above with reciprocal avoidance the groups slip past "
                     "each other; below, with legacy steering, they meet head-on and push until they squeeze "
                     "through.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Same corridor, same twelve agents. Below, my old steering meets head-on and pushes through; above, "
                "they share the dodge. Which looks more human to you? #GameDev #GameAI",
         x_reply=f"Switch between the two steerings yourself, it is open source: https://{REPO}",
         alt="Two copies of a corridor scene stacked. Above, two groups pass smoothly; below, they collide in the "
             "middle and push before getting through."),
    dict(n="17", slug="two-streets", layout="panel: Demo's Crossing in its debug view",
         title="Two groups, one crossing, straight lines",
         hook="Two groups reach the same crossing at the same time.",
         description="Demo's Crossing: two streets 9 units wide cross between four blocks, a group of six on each. "
                     "Their routes are straight lines through each other, so the crossing is settled by avoidance "
                     "alone: each agent finds a gap in the other group.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Two groups reach the same crossing at the same time. Their routes run straight through each other, "
                "so each agent has to find a gap. Should one group have priority? #GameDev",
         x_reply=f"The crossing and its avoidance are open source: https://{REPO}",
         alt="Two groups of six agents, one moving left to right and one bottom to top, cross at an intersection "
             "between four grey blocks, threading through each other."),
    dict(n="18", slug="crossing-old-steering", layout="stacked: Crossing, reciprocal avoidance above, legacy below",
         title="Same crossing, old steering: one left behind",
         hook="Same crossing, same start. Below, my old steering leaves one behind.",
         description="Demo's Crossing twice from the same step: above, with reciprocal avoidance, both groups cross "
                     "and arrive together; below, with legacy steering, one agent is pushed onto the corner of a "
                     "block and has to find its own way round.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Same crossing, same start. Below, my old steering pushes one agent onto a corner and leaves it "
                "behind. Would you wait for the straggler? #GameDev #GameAI",
         x_reply=f"Both steerings are in the open-source lab: https://{REPO}",
         alt="Two copies of a street crossing stacked. Above, both groups cross cleanly; below, one agent gets "
             "caught at a block's corner and lags behind its group."),
    dict(n="19", slug="circle-old-steering", layout="stacked: Circle, reciprocal avoidance above, legacy below",
         title="Sixteen agents, one circle, old steering",
         hook="Sixteen agents cross one circle. Below, the same scene with my old steering.",
         description="Demo's Circle twice from the same step: above, reciprocal avoidance turns the jam in the middle "
                     "into a spiral; below, legacy steering bunches the sixteen agents into a knot, and they come out "
                     "late.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Sixteen agents cross one circle. Above: a spiral. Below, my old steering: a knot in the middle. "
                "Spiral or knot, which would you ship? #GameDev #GameAI",
         x_reply=f"The spiral is open source: https://{REPO}",
         alt="Two copies of sixteen agents crossing a circle, stacked. Above they wind into a neat spiral; below "
             "they bunch up in the middle and come out later."),
    dict(n="20", slug="one-exit", layout="panel: Demo's Bottleneck in its debug view",
         title="Sixteen agents, one narrow exit",
         hook="Sixteen agents, one room, and a single narrow way out.",
         description="Demo's Bottleneck: sixteen agents 0.9 units across leave a room through one exit 2.4 units "
                     "wide, so two fit side by side and never three. Nobody is in charge of the queue. Then they all "
                     "come back.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Sixteen agents, one room, one exit wide enough for two. Nobody is in charge of the queue. Wider "
                "door, or fewer agents: which would you change? #GameDev",
         x_reply=f"Change the scene yourself, the lab is open source: https://{REPO}",
         alt="Sixteen agents in a room funnel through a narrow gap in a wall into the next room, two at a time."),
    dict(n="21", slug="exit-old-steering", layout="stacked: Bottleneck, reciprocal avoidance above, legacy below",
         title="Same exit, old steering: the pile-up",
         hook="Same room, same exit. Below, my old steering piles them up at the door.",
         description="Demo's Bottleneck twice from the same step: above, reciprocal avoidance funnels the agents out "
                     "two by two; below, legacy steering presses them against the door, and the last are still "
                     "squeezing through when the top group is across.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Same room, same exit. Below, my old steering piles everyone up at the door. Ever been in the bottom "
                "crowd, at a concert exit? #GameDev #GameAI",
         x_reply=f"Both steerings, one switch apart, in the open-source lab: https://{REPO}",
         alt="Two copies of a crowd leaving a room through a narrow exit, stacked. Above they flow out evenly; below "
             "they press together at the exit and take longer."),
    dict(n="22", slug="forty-destinations", layout="panel: Demo's Chaos in its debug view",
         title="Forty agents, forty destinations",
         hook="Forty agents, and every one of them is going somewhere else.",
         description="Demo's Chaos: forty agents between five pillars, each walking to a random point of its own and "
                     "then the next. Every crossing of two route lines is a dodge that has to happen. Random, but "
                     "seeded: the same seed gives the same chaos.",
         tags="#Shorts #GameDev #CrowdSimulation",
         x_post="Forty agents, and every one is going somewhere else. Every crossing line is a dodge that has to "
                "happen. What would you measure in this mess? #GameDev",
         x_reply=f"The same seed gives the same chaos on your machine: https://{REPO}",
         alt="Forty round agents with criss-crossing blue route lines move in all directions between five grey "
             "pillars."),
    dict(n="23", slug="how-often-they-bump", layout="panel: Demo's Chaos, with the measured touches",
         title="Forty strangers: how often do they bump?",
         hook="Forty strangers cross one room. How often do they bump into each other?",
         description="Demo's Chaos for a minute on 30 seeds: about 1.43 touches between two agents a minute. A tuning "
                     "search for the avoidance values cut the worst held-out seed from five touches to two. The "
                     "goal, for the guarantee in the works, is zero.",
         tags="#Shorts #GameDev #Simulation",
         x_post="Forty strangers cross one room. Counted over 30 seeds: about 1.4 bumps a minute. Tuning cut the "
                "worst seed from 5 to 2. Good enough, or zero only? #GameDev #Simulation",
         x_reply=f"The experiment harness and its numbers are open source: https://{REPO}",
         alt="Forty agents moving between pillars, with labels for the measured touches: 1.43 a minute, and the "
             "worst seed going from 5 to 2 after tuning."),
    dict(n="24", slug="two-fleets", layout="panel: Demo's Fleet in its debug view",
         title="Two fleets, one track, head-on",
         hook="Two fleets on one track, heading straight for each other.",
         description="Demo's Fleet: two arrow formations of six travel one oval in opposite directions and meet "
                     "head-on twice a lap. Each agent steers with its slot's own speed plus a pull back to its "
                     "place, so the arrows give way and close again.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Two fleets on one track, heading straight for each other. Each agent follows a moving slot, so the "
                "arrows give way and close ranks. Which fleet should have right of way? #GameDev #GameAI",
         x_reply=f"The formations are open source: https://{REPO}",
         alt="Two arrow-shaped groups of six agents travel an oval in opposite directions, meet, pass each other and "
             "re-form."),
    dict(n="25", slug="fleet-old-steering", layout="stacked: Fleet, reciprocal avoidance above, legacy below",
         title="Same fleets, old steering: watch the arrows",
         hook="Two fleets meet head-on. Below, my old steering breaks the formation.",
         description="Demo's Fleet twice from the same step: above, each agent tracks its slot and the arrows close "
                     "again; below, legacy steering seeks one point after another and the arrows scatter. Measured "
                     "over 30 seeds: 0.76 units from the slot against 0.32.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Two fleets meet head-on. Below, my old steering breaks the arrows apart: agents twice as far from "
                "their slots. Tight formation or natural flock, which do you want in a game? #GameDev",
         x_reply=f"Both steerings are in the open-source lab: https://{REPO}",
         alt="Two copies of two arrow formations meeting on an oval, stacked. Above they stay in shape; below they "
             "scatter and straggle back."),
    dict(n="26", slug="figure-eight-swarm", layout="panel: Demo's Swarm in its debug view",
         title="Thirty agents chase one point around an eight",
         hook="Thirty agents chase one moving point around a figure eight.",
         description="Demo's Swarm: one lure runs a figure eight with a pillar at its crossing, and thirty agents "
                     "swarm around it in places laid out like the seeds of a sunflower. At the crossing the swarm "
                     "flows around the pillar.",
         tags="#Shorts #GameDev #Boids",
         x_post="Thirty agents chase one moving point around a figure eight, in places laid out like sunflower "
                "seeds. What should a swarm do when its leader runs into a wall? #GameDev #Boids",
         x_reply=f"The swarm is open source: https://{REPO}",
         alt="A tight round swarm of thirty agents follows a moving point along a figure eight and flows around a "
             "grey pillar."),
    dict(n="27", slug="swarm-old-steering", layout="stacked: Swarm, reciprocal avoidance above, legacy below",
         title="Same swarm, old steering: the comet tail",
         hook="Same swarm, same lure. Below, my old steering stretches it out.",
         description="Demo's Swarm twice from the same step: above, the swarm stays a tight ball around the lure; "
                     "below, legacy steering strings it out behind the lure like a comet's tail. Measured over 30 "
                     "seeds, agents stood more than twice as far from their places.",
         tags="#Shorts #GameDev #Boids",
         x_post="Same swarm, same lure. Below, my old steering strings it out like a comet's tail. Ball or comet: "
                "which swarm looks more alive to you? #GameDev #Boids",
         x_reply=f"Both steerings are in the open-source lab: https://{REPO}",
         alt="Two copies of a swarm following a point, stacked. Above it stays a compact ball; below it stretches "
             "into a long trailing tail."),
    dict(n="28", slug="one-meeting-point", layout="panel: Demo's Rally in its debug view",
         title="Forty agents, six pillars, one meeting point",
         hook="Forty agents, six pillars, and they all want the same place.",
         description="Demo's Rally: forty agents cross between six pillars to a block of slots and back. Today each "
                     "plans its own route. In an experiment they share one flow field instead: routes planned per "
                     "minute fell 67 % and touches from 8.53 to 0.03 a run.",
         tags="#Shorts #GameDev #Pathfinding",
         x_post="Forty agents, six pillars, one meeting point. Forty routes, or one shared flow field? In my "
                "experiment the field cut routes planned by two thirds. Which would you pick? #GameDev #Pathfinding",
         x_reply=f"The flow fields and the experiment are open source: https://{REPO}",
         alt="Forty agents with route lines stream between six grey pillars into a block of parking places, then "
             "return."),
    dict(n="29", slug="rally-old-steering", layout="stacked: Rally, reciprocal avoidance above, legacy below",
         title="Forty agents park: new steering vs old",
         hook="Forty agents park in a block. Below, my old steering can't make them stand still.",
         description="Demo's Rally twice from the same step: above, the block of slots fills and stands still; below, "
                     "with legacy steering, the agents keep pushing each other out of their places.",
         tags="#Shorts #GameDev #GameAI",
         x_post="Forty agents park in a block. Below, my old steering can't make them stand still: they keep "
                "pushing each other out of place. Ever parked like that? #GameDev #GameAI",
         x_reply=f"Both steerings are in the open-source lab: https://{REPO}",
         alt="Two copies of forty agents arriving at a grid of parking places, stacked. Above they settle neatly; "
             "below they keep jostling and never settle."),
    dict(n="30", slug="who-waits", layout="panel: i4sim's Junction crossing showcase",
         title="Two robots, one crossing: who waits?",
         hook="Two robots, one crossing. One of them has to wait.",
         description="i4sim, a factory simulation: a one-cell crossing is a gate, first come, first served, and only "
                     "with a free exit on the far side. The other mover waits at a stop line until the first has "
                     "passed.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots, one crossing. The crossing is a gate: first come, first served, and only with a free "
                "exit. Fair, or too simple for a factory? #Robotics #Simulation",
         x_reply=f"The factory simulation and its traffic rules are open source: https://{REPO}",
         alt="Two square robots approach a cross-shaped intersection from two sides; one waits while the other "
             "drives through."),
    dict(n="31", slug="crossing-no-gate", layout="stacked: Junction crossing, junction traffic on and off",
         title="Same crossing, gate switched off",
         hook="Same crossing, same robots. Below, I switched off the gate.",
         description="i4sim's Junction crossing twice from the same step: above, junction traffic lets one wait for "
                     "the other; below, with that rule off, both drive in together and block each other for good. "
                     "The safety stop keeps them from touching.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Same crossing, same robots. Below, I switched off the gate: both drive in, and neither ever leaves. "
                "Gates on the floor, or smarter robots? #Robotics #Simulation",
         x_reply=f"Switch the rule yourself in the open-source factory: https://{REPO}",
         alt="Two copies of a crossing, stacked. Above, one robot waits and both get through; below, both robots "
             "enter the crossing and stay stuck."),
    dict(n="32", slug="one-lane", layout="panel: i4sim's Corridor passing showcase",
         title="One lane, traffic from both ends",
         hook="A corridor one robot wide, and traffic from both ends.",
         description="i4sim's Corridor passing: the whole one-lane corridor is one zone, held by one mover. The other "
                     "waits in the room outside, far enough back to leave the exit free, and enters only when the "
                     "first is fully out.",
         tags="#Shorts #Robotics #Simulation",
         x_post="A corridor one robot wide, and traffic from both ends. One holds the lane, the other waits with the "
                "exit kept free. And when a third robot shows up? #Robotics",
         x_reply=f"The traffic rules are open source: https://{REPO}",
         alt="A long narrow corridor between two rooms; one robot drives through while the other waits in the "
             "opposite room, then they switch."),
    dict(n="33", slug="lane-no-rule", layout="stacked: Corridor passing, corridor traffic on and off",
         title="One lane, no rule: nose to nose for good",
         hook="Same corridor, same robots. Below, I switched off the one rule that keeps them moving.",
         description="i4sim's Corridor passing twice from the same step: above they take turns; below, without "
                     "corridor traffic, both enter at once and meet nose to nose in the middle, where they stay.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Same one-lane corridor, same robots. Below, without the rule, they meet nose to nose and stay there. "
                "One rule, or one robot that knows to reverse? #Robotics",
         x_reply=f"Switch the rule yourself in the open-source factory: https://{REPO}",
         alt="Two copies of a one-lane corridor, stacked. Above, the robots take turns; below, they meet in the "
             "middle and stop for good."),
    dict(n="34", slug="stuck-or-backs-out", layout="stacked: Corridor retreat, corridor traffic on and off",
         title="Stuck forever, or one backs out",
         hook="Two robots stuck nose to nose. On top, one rule gets them out.",
         description="i4sim's Corridor retreat twice: two movers start facing each other inside a one-lane corridor. "
                     "With corridor traffic, after 0.6 s of no progress the shortest safe way out wins and one "
                     "reverses; without it, they stand there for the whole clip.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots stuck nose to nose in a one-lane corridor. On top, one rule gets them out: 0.6 s stuck, "
                "then the shortest safe way out wins. Negotiate, or follow a rule? #Robotics",
         x_reply=f"The rule and the factory are open source: https://{REPO}",
         alt="Two copies of two robots facing each other in a corridor, stacked. Above, one reverses into a room to "
             "let the other pass; below, neither moves."),
    dict(n="35", slug="agree-on-sides", layout="panel: i4sim's Predictive passing showcase",
         title="Two robots agree on sides before they meet",
         hook="Two robots on a collision course agree on sides, long before they meet.",
         description="i4sim's Predictive passing: two movers head straight at each other across an open floor. They "
                     "are paired early and each given a side lane, checked against the walls and every other mover; "
                     "they pass, then head on to their goals.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Two robots on a collision course agree on sides long before they meet, on lanes checked to be clear. "
                "Should robots just drive on the right, like us? #Robotics",
         x_reply=f"The passing rule is open source: https://{REPO}",
         alt="Two square robots drive toward each other on an open floor, each moves sideways into its own lane, "
             "and they pass."),
    dict(n="36", slug="plan-or-brake", layout="stacked: Predictive passing on and off",
         title="Plan the pass, or brake at the last moment",
         hook="Same robots, same collision course. Only the top pair plans its pass.",
         description="i4sim's Predictive passing twice from the same step: below, without it, the movers drive nose "
                     "to nose and brake in front of each other before they squeeze past; above, they pick their "
                     "sides early.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Same robots, same collision course. Below, they brake nose to nose and squeeze past; above, they "
                "pick sides early. Plan ahead, or trust your reflexes? #Robotics",
         x_reply=f"Both are one switch apart in the open-source factory: https://{REPO}",
         alt="Two copies of two robots meeting head-on, stacked. Above, they sidestep early; below, they stop face "
             "to face before edging past."),
    dict(n="37", slug="no-map", layout="panel: i4sim's H crossing showcase",
         title="Four robots swap corners without a map",
         hook="Four robots swap corners, and not one of them plans a route.",
         description="i4sim's H crossing: on the H floor of the original factory, four movers swap diagonal corners "
                     "through a two-cell bar without path planning. Each steers straight at its goal, slides along "
                     "walls and avoids the others. Open floors only.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Four robots swap corners, and not one plans a route: each steers straight at its goal and slides "
                "along the walls. Do robots need maps, or just good reflexes? #Robotics",
         x_reply=f"The factory simulation is open source: https://{REPO}",
         alt="An H-shaped floor with four robots in its corners; they cross diagonally through the middle bar, "
             "steering around each other."),
    dict(n="38", slug="original-steering", layout="stacked: H crossing on Improved above, Original below",
         title="Same four robots, the original steering",
         hook="Same four robots, same swap. Below, the steering this factory started with.",
         description="i4sim's H crossing twice from the same step: above on Improved, the default; below on Original, "
                     "priority steering alone as in the reference the simulation came from. Below, the four knot up "
                     "in the middle bar and take far longer.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Same four robots, same swap. Below, the steering this factory started with: they knot up in the "
                "middle. Rewrite the old code, or improve it step by step? #Robotics",
         x_reply=f"Both steering profiles are in the open-source factory: https://{REPO}",
         alt="Two copies of four robots crossing an H-shaped floor, stacked. Above they cross quickly; below they "
             "tangle in the middle."),
    dict(n="39", slug="make-way", layout="panel: i4sim's Make way showcase",
         title="A parked robot steps aside",
         hook="A parked robot is in the way. Watch it step aside.",
         description="i4sim's Make way: a mover is parked in a one-cell lane another needs. The stall detector "
                     "notices the stuck mover, the parked one yields into the side bay below and clears the lane, "
                     "then parks again, on the way out and on the way back.",
         tags="#Shorts #Robotics #Simulation",
         x_post="A parked robot is in the way. The stall detector notices, and it steps aside into a bay, then parks "
                "again. Should it move for anyone, or only for urgent loads? #Robotics",
         x_reply=f"The factory simulation is open source: https://{REPO}",
         alt="A robot parked in a narrow lane drives down into a side bay so another robot can pass, then returns "
             "to its place."),
    dict(n="40", slug="no-make-way", layout="stacked: Make way on and off",
         title="Without make way, nobody gets through",
         hook="Same lane, same parked robot. Below, it doesn't know to make way.",
         description="i4sim's Make way twice from the same step: above, the parked mover steps aside; below, with "
                     "make way off, it never moves and the other waits behind it in the lane for the whole clip.",
         tags="#Shorts #Robotics #Simulation",
         x_post="Same lane, same parked robot. Below, it doesn't know to make way, so nobody gets through, ever. "
                "What else should a parked robot be allowed to do? #Robotics",
         x_reply=f"Switch the rule yourself in the open-source factory: https://{REPO}",
         alt="Two copies of a narrow lane with a parked robot, stacked. Above, it moves aside into a bay; below, it "
             "stays and the other robot is stuck behind it."),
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
    # Weeks 2 and 3: a showcase a day, its explainer first and its comparison in the evening,
    # Demo's crowds and i4sim's robots by turns, at 11:00 and 17:00 on holidays and weekends.
    ("Mon 21 Dec", "12:30", "13", "Doorway opens the showcases: the idea at lunch, the old steering against it in the evening."),
    ("Mon 21 Dec", "18:00", "14", "The comparison, at the evening peak."),
    ("Tue 22 Dec", "12:30", "30", "i4sim's first rule, for the robotics audience: the gate, then the deadlock without it."),
    ("Tue 22 Dec", "18:00", "31", "The comparison, at the evening peak."),
    ("Wed 23 Dec", "12:30", "20", "Bottleneck: a crowd everyone knows from a concert exit."),
    ("Wed 23 Dec", "18:00", "21", "The comparison, at the evening peak."),
    ("Thu 24 Dec", "12:30", "32", "The one-lane corridor, and what happens without its rule."),
    ("Thu 24 Dec", "18:00", "33", "The comparison, at the evening peak."),
    ("Fri 25 Dec", "11:00", "26", "Christmas: the swarm, calm to watch, and its comet tail."),
    ("Fri 25 Dec", "17:00", "27", "The comparison, at the evening peak."),
    ("Sat 26 Dec", "11:00", "11", "The maze at the weekend: its loops, then one click through it."),
    ("Sat 26 Dec", "17:00", "12", "The comparison, at the evening peak."),
    ("Sun 27 Dec", "11:00", "39", "Make way: a robot that steps aside, and one that never does."),
    ("Sun 27 Dec", "17:00", "40", "The comparison, at the evening peak."),
    ("Mon 28 Dec", "12:30", "15", "Back to Demo's crowds: the corridor, and the head-on push."),
    ("Mon 28 Dec", "18:00", "16", "The comparison, at the evening peak."),
    ("Tue 29 Dec", "12:30", "35", "Predictive passing: sides agreed early, against braking nose to nose."),
    ("Tue 29 Dec", "18:00", "36", "The comparison, at the evening peak."),
    ("Wed 30 Dec", "12:30", "17", "The crossing, and the straggler the old steering leaves behind."),
    ("Wed 30 Dec", "18:00", "18", "The comparison, at the evening peak."),
    ("Thu 31 Dec", "12:30", "37", "The H without a map, and the steering the factory started with."),
    ("Thu 31 Dec", "18:00", "38", "The comparison, at the evening peak."),
    ("Fri 1 Jan", "11:00", "24", "New Year's Day: the fleets, and how the old steering breaks their arrows."),
    ("Fri 1 Jan", "17:00", "25", "The comparison, at the evening peak."),
    ("Sat 2 Jan", "11:00", "22", "Chaos, then the count of its bumps: a number to argue about."),
    ("Sat 2 Jan", "17:00", "23", "The comparison, at the evening peak."),
    ("Sun 3 Jan", "11:00", "28", "Rally and its flow field, then forty agents that cannot park."),
    ("Sun 3 Jan", "17:00", "29", "The comparison, at the evening peak."),
    ("Mon 4 Jan", "12:30", "19", "The two comparisons of shorts 02 and 07 close the series: the circle and the corridor retreat."),
    ("Mon 4 Jan", "18:00", "34", "The comparison, at the evening peak."),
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
