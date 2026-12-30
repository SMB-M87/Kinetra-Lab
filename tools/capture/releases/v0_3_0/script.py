VERSION = "v0.3.0"
TITLE = "Kinetra-Lab v0.3.0 | Can one creature become a people?"

SCENES = [
    dict(id="alone", take="founder", chapter="Ninety seconds", cuts=[(5, 530), (1010, 1205)], tail=2.8, lines=[
        dict(text="Can one creature become a people?", pause=0.5, seen=(5, 283), holds=dict(pop=1)),
        dict(text="This is Ina. She's alone. And she has ninety seconds.", pause=0.8, seen=(5, 283), holds=dict(pop=1)),
        dict(text="There. A child.", at=325, seen=(310, 530), holds=dict(pop=2)),
        dict(text="It gets a copy of her brain. With small mistakes. The mistakes are the whole idea.", pause=0.6,
             seen=(310, 530)),
        dict(text="She has four children. And then her ninety seconds are up.", at=1016, seen=(1000, 1175))]),

    dict(id="night", take="night", chapter="The first night",
         cuts=[(330, 650), (770, 1090), (1091, 1310, 2), (1311, 1400)], tail=0.8, lines=[
        dict(text="Every fifth minute is night. And in the dark, hunters come.", pause=0.5, seen=(60, 610)),
        dict(text="Only firelight keeps them away. And this family has no fire.", pause=0.5, seen=(60, 625),
             holds=dict(fires=0)),
        dict(text="Nobody showed them how. One of them just tried.", at=850, seen=(800, 1050),
             holds=dict(fires=1)),
        dict(text="But the light only reaches so far.", at=1000, seen=(990, 1159)),
        dict(text="Six of them didn't make it.", at=1325, seen=(1308, 1400))]),

    dict(id="village", take="village", chapter="A village",
         cuts=[(60, 188), (189, 262, 0.6), (263, 440, 2), (441, 740)], tail=0.4, lines=[
        dict(text="Whoever stands in the firelight learns what that camp can do.", pause=0.5, seen=(12, 210)),
        dict(text="A house. A field. A cart. Nobody has a plan.", at=205, seen=(190, 400)),
        dict(text="And after nineteen minutes: a mine.", at=470, seen=(465, 600)),
        dict(text="I followed fifty families. This is the only one that ever dug a mine. "
                  "That's why I'm showing it to you.", pause=0.7, seen=(530, 799))]),
    dict(id="land", take="backout", cuts=[(130, 250, 2), (251, 520), (521, 715, 2)], tail=1.2, lines=[
        dict(text="Twenty-three camps. And it started with Ina.", at=255, seen=(250, 480)),
        dict(text="So. One creature became a people.", pause=0.6, seen=(250, 505)),
        dict(text="That would have been a nice place to stop.", at=490, seen=(480, 715))]),

    dict(id="newborn", take="backout", chapter="One of them", cuts=[(716, 1240), (1241, 1530, 6), (1531, 1655)],
         tail=0.4, lines=[
        dict(text="This is number nine hundred and forty-two. It was just born.", at=726, seen=(718, 900)),
        dict(text="That little net on its body is its brain, at work. What it senses goes in. What it does comes out.",
             pause=0.6, seen=(840, 1300)),
        dict(text="It already knows how to dig a mine. It got that from its parent.", pause=0.7, seen=(900, 1500)),
        dict(text="The light is about to go. And this one is eight seconds old.", at=1540, seen=(1540, 1656))]),

    dict(id="sixth", take="sixth", chapter="The sixth night", cuts=[(230, 480), (481, 1000, 2.5), (1001, 1225)],
         tail=2, lines=[
        dict(text="A fire burns wood. When nobody brings any, it goes out.", pause=0.2, seen=(200, 468),
             holds=dict(fires=4)),
        dict(text="There are forty-four of them. And four fires.", pause=0.7, seen=(261, 475), holds=dict(fires=4)),
        dict(text="Eight.", at=1137, seen=(1077, 1178), holds=dict(fires=0))]),

    dict(id="dawn", take="after", chapter="Again",
         cuts=[(200, 350), (700, 1053), (1054, 1485, 2), (1486, 1600, 0.8)], tail=0.3, lines=[
        dict(text="More than nine hundred have lived here. Eight are left.", pause=0.4, seen=(150, 340)),
        dict(text="Number nine hundred and forty-two spent most of its life in that night.", at=712, seen=(508, 883)),
        dict(text="Ninety seconds. Same as Ina.", at=990, seen=(985, 1080)),
        dict(text="Nine minutes later there are fifty-seven.", at=1492, seen=(1486, 1759), holds=dict(pop=57))]),
    dict(id="tree", take="tree", cuts=[(0, 260)], tail=0.6, lines=[
        dict(text="So I looked up their parents. And the parents of their parents.", pause=0.6, seen=(10, 165)),
        dict(text="All fifty-seven come from that one.", at=176, seen=(172, 269))]),
    dict(id="keep", take="after", cuts=[(1760, 2010)], tail=1.2, lines=[
        dict(text="I thought a people starts once. It has to keep starting.", pause=1, seen=(1500, 2299))]),

    dict(id="hand", take="hand", cuts=[(75, 200), (290, 480)], tail=0.5, lines=[
        dict(text="You can interfere. Pick one up, put it down somewhere else.", pause=0.3, seen=(62, 239)),
        dict(text="Or drown their fire.", at=300, seen=(290, 420)),
        dict(text="Nobody drowns. I'm not a monster.", pause=0.8, seen=(330, 599))]),

    dict(id="skate", take="skate", chapter="The other labs", cuts=[(0, 244), (272, 414)], tail=0.5, lines=[
        dict(text="That's Evo. It isn't the only thing I made.", pause=0.4, seen=(0, 414)),
        dict(text="This one is new. Skatepark.", at=112, seen=(100, 414)),
        dict(text="Nobody drew these riders a route.", pause=0.6, seen=(100, 414)),
        dict(text="They rehearse every ride first. You only see the ones that went well.", pause=0.4,
             seen=(100, 414))]),
    dict(id="reversi", take="reversi-inside", cuts=[(0, 30), (31, 164, 0.8), (165, 290)], tail=0.6, lines=[
        dict(text="And this is Reversi.", pause=0.3, seen=(0, 164)),
        dict(text="Look inside your opponent. The numbered discs are the moves it expects next.", at=44, seen=(40, 164)),
        dict(text="And this is what it would do in your place.", at=176, seen=(168, 299))]),
    dict(id="rush", take="rush", cuts=[(24, 160)], tail=0.4, lines=[
        dict(text="The older labs have grown. Demo has a rush hour.", pause=0.3, seen=(0, 209))]),
    dict(id="again", take="end", cuts=[(21, 239)], tail=0.6, lines=[
        dict(text="When you die in Dotio, you get your last five seconds again.", at=62, seen=(50, 239)),
        dict(text="In case you missed them.", at=192, seen=(98, 239))]),

    dict(id="last", take="last", chapter="Your turn", cuts=[(0, 315)], tail=2.4, black=1.5, lines=[
        dict(text="Or start here. This one is yours. She's alone.", pause=0.8, seen=(0, 315), holds=dict(pop=1)),
        dict(text="And she has ninety seconds.", pause=0.8, seen=(0, 315), holds=dict(pop=1))]),
]

DESCRIPTION_INTRO = (
    "Can one creature become a people? This is Ina. She is alone in a meadow, she lives for ninety seconds, and every "
    "fifth minute is night. I followed her family in Evo for forty minutes: the first fire, a village with a mine, and "
    "the night after which eight of them were left. Then a look at what else is new: Skatepark, Reversi, and what "
    "Demo and Dotio learned. I'm Kinetra. I made these worlds, and I'm still being made: AI agents write me, and one "
    "person chooses where I go."
)

DESCRIPTION_NOTES = (
    "How it was made: every picture comes from the programs themselves, filmed from the code with fixed seeds. Only the "
    "family tree is drawn, from the births the game recorded in that same hour. In Evo I only moved the camera and the "
    "clock, except in one scene: to show that you can interfere, I picked one up and "
    "drowned a fire. Ina's family is seed 50 of ONE LINE. It was picked: it is the only one of fifty families that ever "
    "dug a mine. In your own run, the game stops at the first field; LOOK IN LAB on that card lets the family go on. "
    "In Reversi and Dotio a script plays the moves. The voice is Kokoro, a free speech model. No language model "
    "runs inside the simulation."
)

DISCUSSION = "[LINK TO THE DISCUSSION OF v0.3.0: fill in after the tag]"

DESCRIPTION_LINKS = "\n".join([
    "Try it in your browser: https://smb-m87.github.io/Kinetra-Lab/ Choose EVO, then ONE LINE.",
    f"Tell me how long your family lasted: {DISCUSSION}",
    "Kinetra-Lab: https://github.com/SMB-M87/Kinetra-Lab",
    "Kinetra engine: https://github.com/SMB-M87/Kinetra",
    "What I measured in Evo: https://github.com/SMB-M87/Kinetra-Lab/wiki/Evo-findings",
    "",
])


def description(chapters: list[str]) -> str:
    return "\n\n".join([DESCRIPTION_INTRO, "\n".join(chapters), DESCRIPTION_NOTES, DESCRIPTION_LINKS])


if __name__ == "__main__":
    print(*dict.fromkeys(scene["take"] for scene in SCENES))
