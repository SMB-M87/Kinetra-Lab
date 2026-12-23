# Skatepark cards

The explain cards of everything the skatepark draws, as `card` blocks: Kinetra's [make_cards.py](https://github.com/SMB-M87/Kinetra/wiki/Tools#make_cardspy) compiles them into [cards.h](../src/cards.h) ([how](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs#explain-cards)).

## Table of contents

- [The park](#the-park)
- [The rider](#the-rider)
- [The screen](#the-screen)
- [Watching](#watching)
- [The builder](#the-builder)
- [Your parks](#your-parks)
- [The settings panel](#the-settings-panel)

[Parent guide](https://github.com/SMB-M87/Kinetra-Lab/wiki/Labs) · [Documentation index](https://github.com/SMB-M87/Kinetra-Lab/wiki/Home)

## The park

```card id=skatepark.park.terrain
title: Grass
what: The ground around the park.
why: Its height comes from a grid of numbers; wheels roll on it as on anything else.
try: Ride onto it from the asphalt and feel the slope.
```

```card id=skatepark.park.ground
title: Flat ground
what: Smooth ground at street height, in asphalt or sand.
why: Nothing pushes you here: you keep only the speed you bring or push for.
try: Push with up until the speed stops rising.
```

```card id=skatepark.park.platform
title: Platform
what: A raised floor that carries other parts.
why: Its height is energy you can spend: rolling off it gives speed.
try: Roll down one of the banks beside it without pushing.
```

```card id=skatepark.park.bowl
title: Bowl
what: A pool with round walls and a metal edge, the coping.
why: The walls turn speed into height and back, so a ride can go on without a push.
try: Drop in and hold up: the rider pumps the walls and gains height each time, up to the edge.
```

```card id=skatepark.park.bank
title: Bank
what: A flat slope between two heights.
why: It turns your direction gently, so it costs almost no speed.
try: Ride up at an angle and lean to carve back down.
```

```card id=skatepark.park.kicker
title: Kicker
what: A short ramp that ends in the air.
why: The faster you leave it, the higher and farther you fly.
try: Release POP at its edge to add your jump to the ramp's.
```

```card id=skatepark.park.quarter
title: Quarter pipe
what: A wall that curves from flat to steep, with coping on top.
why: The curve turns your speed upward; you come down backwards or turn in the air.
try: Ride up with 15 km/h, wait, and come back down.
```

```card id=skatepark.park.funbox
title: Funbox
what: Ramps up and down around a small deck, with a ledge and a bench.
why: It gives several ways over the same box.
try: Ride up one side, pop on the deck and land on the way down.
```

```card id=skatepark.park.pad
title: Manual pad
what: A low, wide block.
why: It is low enough to pop onto without a ramp.
try: Hold POP, let go just before the edge, and land on top.
```

```card id=skatepark.park.ledge
title: Ledge
what: A long block with sharp edges.
why: Its edge is made for grinding, and its height for a good pop.
try: Ride beside it, then try to pop onto it.
```

```card id=skatepark.park.down_ledge
title: Down ledge
what: A ledge that follows a slope down.
why: It carries you from the platform to the street without touching the bank.
try: Pop onto its flat start and roll off the end.
```

```card id=skatepark.park.stairs
title: Stairs
what: Eight steps between the platform and the street.
why: Wheels catch on steps, so you fly over them or fall.
try: Take speed on the platform and pop before the first step.
```

```card id=skatepark.park.square_rail
title: Square rail
what: A low metal bar on posts, with a flat top.
why: The wheels do not fit on it: it is there to slide along.
try: Pop over it from the side.
```

```card id=skatepark.park.round_rail
title: Round rail
what: A low metal tube on posts.
why: A round top is harder to balance on than a square one.
try: Pop over it from the side.
```

```card id=skatepark.park.down_rail
title: Down rail
what: A handrail along the stairs or a bank.
why: It goes down as steeply as what it stands beside.
try: Look at it from the side to see the slope it follows.
```

```card id=skatepark.park.speed_bump
title: Speed bump
what: A round hump in the ground.
why: Going over it slowly is a roll, going over it fast is a jump.
try: Ride over it twice, at 5 and at 15 km/h.
```

## The rider

```card id=skatepark.ride.rider
title: The rider
what: The person on the board: crouches, leans, pushes, falls and gets up.
why: Bent knees and spread arms show what the ride does; the figure never moves the board.
try: Hold POP to see the knees bend, then let go.
```

## The screen

```card id=skatepark.hud.help
title: Explain mode
what: This button explains whatever you point at.
why: The ride waits while you read.
try: Point at the strip or a button, or at a ramp from behind the board.
```

```card id=skatepark.hud.strip
title: Speed, state and trick
what: How fast you ride, what the rider does now and the last trick you landed.
why: Speed is what every ramp and jump lives on.
try: See the speed fall on the way up a wall and return on the way down.
```

```card id=skatepark.hud.watch
title: Watch
what: Shows riders who use this park on their own; also V, or up with A and B on a controller.
why: They ride with the same controls as you, so what they do you can do too.
try: Press it, click a rider and come back with RIDE.
```

```card id=skatepark.hud.camera
title: Next camera
what: Switches between behind the board and the map; C does the same.
why: The map shows the whole park and where you are in it.
try: Open the map and turn the wheel to come closer.
```

```card id=skatepark.hud.restart
title: Back to the start
what: Puts the board back at the start; R does the same.
why: After a fall you also get up by yourself, where you last rode safely.
try: Press it when you are lost.
```

```card id=skatepark.hud.pause
title: Pause
what: Stops the time and lets it go on; P does the same.
why: Space pops here, so it cannot pause as in the other labs.
try: Pause in the middle of a jump.
```

```card id=skatepark.hud.stick
title: Riding stick
what: Put your thumb down on the left and push it where you want to go.
why: Up pushes, down brakes, left and right lean; in the air they turn the board.
try: Hold it up until the board rolls, then lean.
```

```card id=skatepark.hud.pop
title: POP
what: Hold to crouch, let go to jump.
why: The jump starts when you let go, so you choose the moment; holding longer adds no height.
try: Hold it on the way to a ledge and let go just before the edge.
```

```card id=skatepark.hud.trick
title: TRICK
what: In the air, hold it with left, right or down for a flip, or with up for a grab.
why: The board turns under your feet; the trick counts if the turn is done before the wheels land.
try: Pop at speed, then hold TRICK and left; land too early and you fall.
```

```card id=skatepark.hud.build
title: Build
what: Opens the builder, where you place, move, turn and remove parts; B does the same.
why: The ride waits where it is and goes on in the park you changed.
try: Place a kicker in front of you and ride over it.
```

## Watching

```card id=skatepark.watch.strip
title: The chosen rider
what: Which rider you follow, its speed and height, what it does, and its jumps and falls.
why: Every rider uses the same controls as you do, so these are numbers you can reach yourself.
try: Pick another rider and compare their speed in the bowl.
```

```card id=skatepark.watch.mark
title: The chosen rider's number
what: Hangs over the head of the rider in the strip.
why: In the free camera it shows where that rider is, also behind concrete.
try: Press NEXT and see the number jump to another rider.
```

```card id=skatepark.watch.rider
title: A rider
what: One of the riders in this park, who finds a line alone.
why: Each rehearses the next line first, so they rarely fall and keep out of each other's way.
try: Click this rider to follow the ride.
```

```card id=skatepark.watch.ride
title: Ride yourself
what: Goes back to your own ride; V does the same, or up with A and B on a controller.
why: Your ride stood still while you watched and goes on where you left it.
try: Watch a rider take the stairs, press it and take them yourself.
```

```card id=skatepark.watch.camera
title: Next camera
what: Goes from the drone to the free camera, to behind the rider, and back; C does the same.
why: The drone shows the line, the free camera the park, and behind the rider you feel the speed.
try: Fly to the bowl with the free camera and wait for a rider.
```

```card id=skatepark.watch.next
title: Next rider
what: Chooses the next rider; SPACE and the controller's A do the same.
why: A rider who is far away is hard to click.
try: Press it until you find a rider in the bowl.
```

```card id=skatepark.watch.pause
title: Pause
what: Stops the riders and lets them go on; P does the same.
why: The camera still moves, so you can look at a jump from every side.
try: Pause in the middle of a jump and turn the drone.
```

```card id=skatepark.watch.stick
title: Flying stick
what: Put your thumb down on the left and push it where you want to fly.
why: Up flies where you look, so look down to come down.
try: Hold it up and drag with the other thumb.
```

## The builder

```card id=skatepark.build.strip
title: What you hold and how full the park is
what: The part in your hand, the number of parts, how full the park is, and why a place is refused.
why: A phone can only draw so much, so a park has room for a limited number of parts and shapes.
try: Hold a part over another one and read why it cannot stand there.
```

```card id=skatepark.build.move
title: Move
what: Picks up a part that already stands in the park; put it down in another place.
why: What stands on a part goes along, so a platform keeps its rail.
try: Pick up a platform with a rail on it and turn it before you put it down.
```

```card id=skatepark.build.parts
title: More parts
what: Shows the parts that do not fit on the screen; Q and E go through all of them.
why: There are more parts than a small screen can show at once.
try: Go on until you reach the bowl.
```

```card id=skatepark.build.place
title: Place
what: Puts the part where you see it; a click in the park or SPACE does the same.
why: Blue fits, red does not, and the line above the buttons says why.
try: Place a bank against a platform of the same height.
```

```card id=skatepark.build.turn
title: Turn
what: Turns the part 45 degrees; R does the same.
why: Eight directions are enough to build corners, and the parts still line up.
try: Turn a quarter pipe until it faces another one.
```

```card id=skatepark.build.remove
title: Remove
what: Takes the part you point at out of the park; G does the same.
why: What stood on it goes along, because nothing can hang in the air.
try: Remove a platform, then bring all of it back with UNDO.
```

```card id=skatepark.build.undo
title: Undo
what: Takes back your last change; U does the same.
why: Every change since you opened the park can be taken back, one at a time.
try: Press it until it turns grey: the park is as it was.
```

```card id=skatepark.build.view
title: Turn the view
what: Turns the camera 45 degrees around the place you look at; C does the same.
why: A high part can hide what stands behind it.
try: Look at your park from all eight sides.
```

```card id=skatepark.build.zoom
title: Zoom
what: Goes from near to far in three steps; V, the wheel and two fingers zoom as well.
why: Near is for placing exactly, far is for the plan of the whole park.
try: Zoom out before you place a bowl.
```

```card id=skatepark.build.parks
title: Parks
what: Opens the list with your parks, where you save this one and open another; P does the same.
why: A park you save is still there the next time you play.
try: Save your park, change it, then open the saved one again.
```

```card id=skatepark.build.ride
title: Ride
what: Closes the builder and rides on in the park as it is now; B does the same.
why: When a part now stands where you were, you begin at the flag, the start.
try: Change one part and ride the same line again.
```

## Your parks

```card id=skatepark.parks.panel
title: Your parks
what: Here you save the park you build, and open, rename, copy, share or remove your parks.
why: They are files on this device, or in this browser when you play on a web page.
try: Save a park before you try something wild in it.
```

```card id=skatepark.parks.save
title: Save
what: Keeps the park in the builder under the name it has; a new park gets a name of its own.
why: Riding never saves by itself, so you decide which version stays.
try: Save, change one part, and see that SAVE lights up again.
```

```card id=skatepark.parks.save_as
title: Save as
what: Keeps the park in the builder as a second park, with another name.
why: The park you opened stays as it was.
try: Open a park, change it, and keep both.
```

```card id=skatepark.parks.list
title: A park
what: A park you can choose: the one that comes with Skatepark, or one of yours.
why: A file that cannot be opened stays in the list, because only you decide what goes.
try: Choose one and read below the list what it holds.
```

```card id=skatepark.parks.told
title: About this park
what: What you just did, or what the chosen park holds and why it cannot be opened.
why: A park from a newer version of Skatepark opens once this one is up to date.
try: Choose another park and watch this line.
```

```card id=skatepark.parks.open
title: Open
what: Puts the chosen park in the builder; the ride begins at its flag.
why: It takes the place of the park you have now, so you are asked first when that one is not saved.
try: Open the park that comes with Skatepark and ride it as new.
```

```card id=skatepark.parks.rename
title: Rename
what: Gives the chosen park another name.
why: It needs a keyboard; on a phone or with a controller a park keeps the name it got.
try: Name a park after the line you like most in it.
```

```card id=skatepark.parks.copy
title: Copy
what: Keeps a second one of the chosen park, with copy behind its name.
why: You can change the copy freely; the first stays as it is.
try: Copy the park that comes with Skatepark and rebuild it.
```

```card id=skatepark.parks.hand_out
title: Share
what: Saves the chosen park as a file, in your downloads. Send that file to somebody else.
why: It holds the parts and the start, and opens on any phone or computer with Skatepark.
try: Send a friend your park and ask which line they like most.
```

```card id=skatepark.parks.remove
title: Remove
what: Takes the chosen park off this device, after a question.
why: It cannot be brought back; the park in the builder stays where it is.
try: Remove a copy you no longer need.
```

```card id=skatepark.parks.more
title: More parks
what: Shows the parks that do not fit in the list; the wheel or a drag does the same.
why: A small screen shows only a few parks at once.
try: Drag the list with your finger.
```

```card id=skatepark.parks.open_file
title: Open a file
what: Opens a park file that somebody gave you, and keeps it with your parks.
why: Nothing of yours is replaced; a park with a name you already have gets a number behind it.
try: On a computer you can also drop the file on this window.
```

```card id=skatepark.parks.back
title: Back
what: Goes back to the builder; P, ESC or B on a controller do the same.
why: Nothing in your park changes by looking here.
try: Press P twice: you are back where you were.
```

```card id=skatepark.parks.name
title: The name
what: The name this park gets.
why: Every park gets a name by itself, such as Park 3; with a keyboard you can choose another.
try: Type the name of the line you like most in it.
```

```card id=skatepark.parks.keep
title: Keep
what: Saves the park under this name; ENTER does the same.
why: When you already have a park with this name, you are asked first.
try: Type nothing, and the park gets the name you see in the field.
```

```card id=skatepark.parks.cancel
title: Cancel
what: Goes back without a new name; ESC or B on a controller do the same.
why: Nothing is saved or changed.
try: Press it and see that your park is as it was.
```

```card id=skatepark.parks.question
title: A question
what: Something could be lost here, so nothing happens before you choose.
why: A park that is gone cannot be brought back.
try: Take the first answer when you are not sure.
```

```card id=skatepark.parks.unsaved
title: A park you did not save
what: Skatepark kept what you built and did not save last time: go on, throw it away or choose later.
why: A park you saved under the same name stays as it was until you save again.
try: Close Skatepark in the middle of building and start it again.
```

## The settings panel

```card id=skatepark.settings.riders
title: Riders
what: How many riders use the park: eight, four or two. It starts with four.
why: Eight fill the park but are more work for the device, and a big park leaves room for fewer.
try: Turn on FRAME TIMES and compare the first number with the last.
```

```card id=skatepark.settings.watch_controls
title: Watch controls
what: The keys, buttons and touches of watching.
why: The controller has a stick and two buttons here, so holding B gives the stick a second job.
try: Open it and read the lines.
```

```card id=skatepark.settings.panel
title: Settings panel
what: The panel of settings, help and the way out.
why: The ride waits while it is open.
try: Open the help row to read the controls.
```

```card id=skatepark.settings.settings_button
title: Settings
what: Opens the settings panel; Ctrl does the same.
why: Calm mode, the frame times and the way back to the launcher are in it.
try: Open it and read the controls.
```

```card id=skatepark.settings.gif_button
title: GIF
what: Saves the last ten seconds on screen as a GIF; F9 does the same.
why: The lab keeps those frames while you ride, so you press after a good trick, not before it.
try: Press it and read in the note where the file is.
```

```card id=skatepark.settings.calm_mode
title: Calm mode
what: Shows every lab without flashes, shake or quick fades; here the lens stays the same.
why: A picture that stretches with speed can cause discomfort; the ride is the same either way.
try: Turn it on and ride down a bank.
```

```card id=skatepark.settings.sound
title: Sound
what: Plays the ride and the buttons, at a low volume.
why: You hear what you roll or grind on, how fast you go and how hard you land.
try: Turn it off, then open another lab: it stays off for the run.
```

```card id=skatepark.settings.volume
title: Volume
what: Sets how loud every sound plays, from 0 (silent) to 1; it starts at 0.3.
why: Softer sounds, the same ride.
try: Drag it to 0: everything is silent while SOUND stays on.
```

```card id=skatepark.settings.frame_times
title: Frame times
what: Shows the graph of how long each frame took.
why: A steady line under 17 ms is 60 pictures a second; a spike is a late one.
try: Turn it on and ride through the bowl.
```

```card id=skatepark.settings.hour
title: Hour
what: Sets the time of day: morning, noon, late in the afternoon or evening.
why: A low sun throws long shadows and turns the concrete warm; the ride is the same at any hour.
try: Choose 20 and look at the houses beyond the trees.
```

```card id=skatepark.settings.detail
title: Detail
what: Sets how many pixels the park is drawn with: all, three quarters each way, or half.
why: Fewer pixels are faster but hide the ground's grain; a slow device lowers it until you choose.
try: Turn on FRAME TIMES and compare FULL with LOW.
```

```card id=skatepark.settings.shadows
title: Shadows
what: Sets how sharp the shadows of the sun are, or turns them off.
why: HALF costs a phone less memory; without them a soft spot shows what the board is above.
try: Turn them off and jump: the spot stays straight below the board.
```

```card id=skatepark.settings.fine_grain
title: Fine grain
what: Draws the small grains of concrete, asphalt, wood and metal.
why: They cost work for each pixel; the first touch on a phone turns them off.
try: Turn it off and look at the asphalt beside the board.
```

```card id=skatepark.settings.data_folder
title: Data folder
what: Names the folder where the launcher keeps your settings, results and scene files.
why: They are plain files: copy the folder to the same place on another computer to take them along.
try: Press it to read how to move or forget them.
```

```card id=skatepark.settings.export
title: Export
what: Downloads everything this browser keeps for Kinetra-Lab as one file.
why: A browser keeps its data for itself; a file carries it to another browser or computer.
try: Export, then choose IMPORT in another browser.
```

```card id=skatepark.settings.import
title: Import
what: Takes a file of EXPORT, or a scene file of Demo, from your computer.
why: It replaces what this browser keeps under the same names, then the page starts again.
try: Import the file you exported elsewhere.
```

```card id=skatepark.settings.this_browser
title: This browser
what: Says whether this browser keeps your data or may clear it, and how much there is.
why: A browser may clear a page's data to make room, a phone's soonest, unless it agreed to keep it.
try: Press it to read what this browser answered, then EXPORT a copy.
```

```card id=skatepark.settings.controls
title: Controls
what: The keys, buttons and touches of the ride.
why: The controller has a stick and two buttons here; the rest are keys and screen buttons.
try: Open it and read the lines.
```

```card id=skatepark.settings.building
title: Building
what: The keys and controller buttons that change the park.
why: Everything has its own key, so building goes fast once you know them.
try: Open the row, close the panel and press R while a part follows the pointer.
```

```card id=skatepark.settings.launcher
title: Launcher
what: Back to the menu with all labs.
why: Your place in the park is not kept.
try: Pick another lab, then come back.
```

```card id=skatepark.settings.resume
title: Resume
what: Closes the panel; the ride goes on.
why: The board is as you left it.
try: Close the panel with Ctrl instead.
```

```card id=skatepark.settings.exit
title: Exit
what: Closes the program.
why: Your place in the park is not kept.
try: Finish your line first.
```
