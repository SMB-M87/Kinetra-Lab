# Testing Evo's files, replays and program

A world can be stopped, written to a file and continued on another computer. The promise is not that it "looks the same" but that it is the same, down to the last bit. This page tells how that is tested, what happens to damaged files, and how the command line is checked.

## Table of contents

- [Stop, store, go on](#stop-store-go-on)
- [Old versions](#old-versions)
- [Damaged files](#damaged-files)
- [Creature codes and generations](#creature-codes-and-generations)
- [The world of the release](#the-world-of-the-release)
- [A creature sent in](#a-creature-sent-in)
- [Recording and observing](#recording-and-observing)
- [The program](#the-program)

[Evo: tests](Evo-tests) · [Documentation index](Home)

## Stop, store, go on

A test runs a world, stores it and restores it. Then the original and the copy both run on and are compared, a cheap hash every tick and everything every second. This one test catches any state you forgot to store ([world_state_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/world_state_tests.cpp)).

It is repeated for worlds that have something special to forget: hunters, patches with a deaf line, a settlement with know-how, a rift before and after its gate opens, minds in the middle of a life, bodies in the middle of a turn, a night with its pack, a river with a trip under way, a drought with time left, a closed ecology with sleeping squares and a smoking kiln.

A random stream has a test of its own. It is written and read at every place in its batch that matters, and then draws the same 2,000 numbers.

The browser needs a check too, because its C++ library [keeps a random stream differently](Evo-reference-files#the-same-on-every-computer). `kinetra_evo_world_check` is a small program that runs natively among the tests, and as WebAssembly under node in CI's [web job](Work-ci-jobs#web). It loads the stored open world, plays on, and compares two later ticks with fingerprints recorded from the native build. It also stores small meadows and lets the copy run beside the original ([world_check.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/world_check.cpp)). The ticks after loading are what counts: a stream that was read wrongly can still be written back as the same text.

If you add a member to a creature or a camp, the code that writes a world does not compile until you give it a place. If you add a *feature*, add its world to this list.

## Old versions

A world is written in the oldest version that can hold it. So the tests hold two things: a world without the new feature is stored as before, and a file from an earlier version reads with today's defaults. The stored open world and the stored schools must come out byte for byte as they went in.

## Damaged files

Reading a broken file must end in a refusal *that says why*. Fourteen kinds of damage are tried on a stored world, twelve on a generation and thirteen on a school's record. For the closed ecology there are more: a ledger that does not balance, cells that do not add up to it, a negative amount.

## Creature codes and generations

A code keeps each gene of a brain within half a step and the role exactly, and encoding it again gives the same code. Text that was wrapped by a mail program still reads. A mistyped code is refused ([code_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/code_tests.cpp)).

A generation is stored exactly, without rounding, and founds a meadow of precisely its brains ([archive_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/archive_tests.cpp)). The program's own store names its files so that they sort by age, and removes the oldest first when it is full. A store without room says so.

## The world of the release

The file that ships with a release is tested as a file *and* as a world ([open_world_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/open_world_tests.cpp)). Under today's rules it must be the open, settling world on its own seed, with a living tribe from every school. The hunter stored beside it must be a hunter.

Before a release, tribes that have become too small get new members. The cases try a depleted tribe, an extinct one and a world without room.

## A creature sent in

A file from someone else goes into a world you want to keep, so the tests ask what it could break ([newcomer_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/newcomer_tests.cpp)). A damaged or oversized file is refused with its reason, and every refusal leaves the world unchanged. The heaviest brain a file may hold must leave every creature at a finite place. The same creature, world and moment give the same run, also through a stored world. The report is held to a line that lasts, one that dies out, and one that does both.

The [ways in from the window](Evo-playing-newcomer) have tests of their own. [destination_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/destination_tests.cpp) picks the world to go to, also from a store that fails while it is read. [creature_files_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/creature_files_tests.cpp) keeps a creature and lets it in again, and [newcomer_view_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/newcomer_view_tests.cpp) holds the name, the panel and the line's card.

## Recording and observing

**A recorded run replays** to a chosen tick with the same fingerprints. When a replay goes wrong on purpose, it names the frame and the reason ([record_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/record_tests.cpp)).

**A steered run replays too.** One run uses every tool and every [rule](Evo-rules), on a new world and on the release's, and must come out the same frame by frame. Every bad command must be refused with its reason and leave the world as it was ([control_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/control_tests.cpp)). `kinetra_evo_control_record_session` does it with the real program, over a real connection.

**Observing changes nothing.** The release's world runs for 70 seconds while it is observed. Every birth and death must be in the files once, the totals must match the world's own tally, and the world must equal one that nobody observed. The same bytes must come out when the files go to memory. A replay must write the same files as the session it repeats, and a restart a folder of its own ([observatory_tests.cpp](https://github.com/SMB-M87/Kinetra-Lab/blob/main/labs/evo/tests/observatory_tests.cpp)).

## The program

The cases named `kinetra_evo_arguments:` start the real program. Most check that a senseless combination of options is refused with a clear message. These do more:

- `mode-options` gives each mode every option of the usage text that it does not take, and each must be refused; an option that is in the usage text but not in this test fails it;
- `world` stores a world, goes on from the file, and compares the result byte for byte with one long run;
- `tournament` compares each pairing with two separate duels, and checks points and ties;
- `newcomer-walks-in` and `newcomer-graduates` send a creature into the release's world, and check its column and its report;
- `hold-school` holds a very short school and duels with its graduate;
- `one-line-ladder` prints the ladder of the measurement.

`kinetra_evo_duel` prints a creature's code and lets it fight itself, once as text and once from a file. `kinetra_smoke:evo` opens the window for 120 frames, `kinetra_smoke:evo-observe` observes one, `kinetra_smoke:evo-send` sends a creature into one, `kinetra_smoke:evo-record` films six simulated seconds, and `kinetra_smoke:evo-scene` films one scene of the list and checks that bad input leaves no file.

The launcher has [its own tests](Launcher), which hold its five Evo cards, that four start one line at their own place and the fifth opens the release's world, that SEND leads from a finished run into it, and that the older names of `--habitat` still work.
