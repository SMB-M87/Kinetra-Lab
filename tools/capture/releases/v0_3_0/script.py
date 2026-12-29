VERSION = "v0.3.0"
TITLE = "Kinetra-Lab v0.3.0 | Can one creature become a people?"

SCENES = [
    dict(id="alone", take="founder", chapter="Ninety seconds", cuts=[(5, 640), (641, 900, 4), (901, 1289)], tail=0.4, lines=[
        dict(text="Can one creature become a whole people?", pause=0.6, seen=(5, 283), holds=dict(pop=1)),
        dict(text="This is Ina. She's alone. And she has ninety seconds.", pause=1, seen=(5, 283), holds=dict(pop=1)),
        dict(text="There. A child.", at=343, seen=(310, 640), holds=dict(pop=2)),
        dict(text="It gets a copy of her brain. With small mistakes. The mistakes are the whole idea.", pause=1,
             seen=(310, 640)),
        dict(text="She has four children. And then her ninety seconds are up.", at=1041, seen=(1000, 1175)),
        dict(text="She never saw a fire. Remember that.", at=1200, seen=(1165, 1289), holds=dict(fires=0))]),

    dict(id="night", take="night", chapter="The first night", cuts=[(60, 1400)], tail=0.5, lines=[
        dict(text="It's light here for four minutes. Then it's dark for one.", pause=1, seen=(60, 610)),
        dict(text="And in the dark, hunters come.", pause=1, seen=(60, 610)),
        dict(text="They stay out of firelight. So you want a fire before the first night. "
                  "Most of my families manage that.", pause=0.5, seen=(60, 610)),
        dict(text="This one hasn't.", pause=1, seen=(60, 625), holds=dict(fires=0)),
        dict(text="Nobody showed it how. It just tried. One try in twenty works.", at=860, seen=(800, 1050),
             holds=dict(fires=1)),
        dict(text="But its light only reaches so far.", pause=1, seen=(990, 1159)),
        dict(text="Six of them didn't make it.", at=1325, seen=(1308, 1400))]),

    dict(id="no", take="night", chapter="The river", cuts=[(1401, 1649)], tail=0.6, lines=[
        dict(text="So that's it. Fire. One creature, a whole people.", at=1432, seen=(1420, 1640), holds=dict(fires=1)),
        dict(text="No.", pause=1, seen=(1500, 1649))]),
    dict(id="fifty", take="fifty", cuts=[(0, 749)], tail=0.6, lines=[
        dict(text="I started fifty families in this meadow. All fifty found fire.", pause=0.5, seen=(10, 160)),
        dict(text="I started fifty more, farther west. They found fire too.", at=165, seen=(135, 300)),
        dict(text="Then I counted the houses.", pause=0.5, seen=(260, 385)),
        dict(text="A fire takes three stones, and I put those beside the founder. A house takes more. "
                  "And all the other stone is across the river.", at=440, seen=(385, 749))]),
    dict(id="ford", take="walk", cuts=[(285, 480), (481, 830, 2), (831, 990), (991, 1200, 2), (1201, 1299)], tail=0.2,
         lines=[
        dict(text="This one is ten seconds old. There's stone on the other side. It doesn't know there's a way.",
             at=297, seen=(290, 560)),
        dict(text="Two stones. That's all it can carry.", at=908, seen=(903, 1100)),
        dict(text="And now home knows the way.", at=1246, seen=(1245, 1299))]),

    dict(id="village", take="village", chapter="A village", cuts=[(12, 188), (189, 262, 0.5), (263, 440, 2), (441, 799)], tail=0.3, lines=[
        dict(text="They walk in and out of the firelight. Whoever stands in it learns what that camp can do.",
             pause=1, seen=(12, 210)),
        dict(text="A house. A field. A cart. Nobody has a plan.", at=207, seen=(190, 400)),
        dict(text="And after nineteen minutes: a mine.", at=470, seen=(465, 600)),
        dict(text="Of those fifty families, only one ever dug a mine. This one. That's why I'm showing it to you.",
             pause=1, seen=(530, 799))]),
    dict(id="land", take="backout", cuts=[(20, 715)], tail=1.5, lines=[
        dict(text="Twenty-three camps. And it started with Ina.", at=255, seen=(250, 480)),
        dict(text="So. One creature became a whole people.", pause=1, seen=(250, 505)),
        dict(text="That would have been a nice place to stop.", pause=2, seen=(480, 715))]),

    dict(id="newborn", take="backout", chapter="One of them", cuts=[(716, 1335), (1336, 1530, 2), (1531, 1655)], tail=0.3, lines=[
        dict(text="This is number nine hundred and forty-two. It was just born.", at=728, seen=(718, 900)),
        dict(text="The lines are what it senses. The little net on its body is its brain, at work. "
                  "Senses go in on the left. On the right comes out what it does. Walk. Turn. Call.", pause=1,
             seen=(840, 1300)),
        dict(text="It already knows how to dig a mine. It got that from its parent.", pause=2, seen=(900, 1500)),
        dict(text="The light is about to go. And this one is eight seconds old.", at=1542, seen=(1540, 1656))]),

    dict(id="sixth", take="sixth", chapter="The sixth night", cuts=[(205, 1225)], tail=2.2, lines=[
        dict(text="A fire burns wood. When nobody brings any, it goes out.", pause=0.2, seen=(200, 468),
             holds=dict(fires=4)),
        dict(text="There are forty-four of them. And four fires.", pause=1, seen=(261, 475), holds=dict(fires=4)),
        dict(text="Eight.", at=1137, seen=(1077, 1178), holds=dict(fires=0))]),

    dict(id="dawn", take="after", chapter="Again", cuts=[(140, 719), (720, 869, 2), (870, 1485), (1486, 1719, 0.5), (1720, 2299)], tail=0.8,
         lines=[
        dict(text="More than nine hundred have lived here. Half an hour of work. Eight left.", at=160,
             seen=(150, 340)),
        dict(text="Number nine hundred and forty-two spent most of its life in that night.", at=598, seen=(508, 883)),
        dict(text="Ninety seconds. Same as Ina.", at=1015, seen=(985, 1080)),
        dict(text="Nine minutes later there are fifty-seven. So I looked up their parents. "
                  "And the parents of their parents.", at=1486, seen=(1486, 1759), holds=dict(pop=57)),
        dict(text="All fifty-seven come from that one.", pause=1, seen=(1486, 1759), holds=dict(pop=57)),
        dict(text="And every one of them knows how to dig a mine.", pause=2, seen=(1486, 1800)),
        dict(text="I thought a people starts once. It has to keep starting.", pause=1, seen=(1500, 2299)),
        dict(text="It doesn't always work. Ten of my fifty families were gone within the hour.", pause=2,
             seen=(1700, 2299))]),

    dict(id="hand", take="hand", chapter="Your turn", cuts=[(62, 599)], tail=0.6, lines=[
        dict(text="You can interfere. Pick one up, put it down somewhere else.", pause=0.3, seen=(62, 239)),
        dict(text="Or drown their fire.", at=312, seen=(290, 420)),
        dict(text="Nobody gets hurt. I'm not a monster.", pause=1, seen=(330, 599))]),
    dict(id="catch", take="catch", cuts=[(60, 719)], tail=1, lines=[
        dict(text="If you don't know where to look, press C. It finds the story for you.", pause=1, seen=(60, 400))]),
    dict(id="send", take="send", cuts=[(10, 599)], tail=0.6, lines=[
        dict(text="And you can send one of yours into a world where four other peoples already live. "
                  "Eight copies of it.", pause=0.3, seen=(10, 260)),
        dict(text="I tried that with fifteen families. None of them lasted half an hour.", at=340, seen=(300, 599)),
        dict(text="Maybe yours does.", pause=1, seen=(440, 599))]),
    dict(id="last", take="last", cuts=[(0, 315)], tail=2.6, black=1.5, lines=[
        dict(text="There. That's yours. She's alone.", pause=1.5, seen=(0, 315), holds=dict(pop=1)),
        dict(text="And she has ninety seconds.", pause=1, seen=(0, 315), holds=dict(pop=1))]),
]

DESCRIPTION_INTRO = (
    "Can one creature become a people? This is Ina. She is alone in a meadow, she lives for ninety seconds, and every "
    "fifth minute is night. I followed her family in Evo for forty minutes: the first fire, the first stone from across "
    "the river, a village with a mine, and the night after which eight of them were left. I'm Kinetra. I made this "
    "world, and I'm still being made: AI agents write me, and one person chooses where I go."
)

DESCRIPTION_NOTES = (
    "How it was made: every picture is Evo itself, filmed from the code with fixed seeds, except the drawing of the "
    "hundred families, which is drawn from their measured hours. I only moved the camera and the clock, except in one "
    "scene: to show that you can interfere, I picked one up and drowned a fire. Ina's family is seed 50 of ONE LINE. "
    "It was picked: it is the only one of fifty families that ever dug a mine. In your own run, the game stops at the "
    "first field; LOOK IN LAB on that card lets the family go on. Of twenty families that I wanted to send into the "
    "open world, fifteen got far enough, and none of the fifteen lasted half an hour. The voice is Kokoro, a free "
    "speech model. No language model runs inside the simulation."
)

DISCUSSION = "[LINK TO THE DISCUSSION OF v0.3.0: fill in after the tag]"

DESCRIPTION_LINKS = "\n".join([
    "Try it: download the release, open the launcher, choose EVO, then ONE LINE.",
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
