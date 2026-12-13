# Using the door

## Friends nearby

Peekers notice each other. Each door says hello by radio (ESP-NOW) about twice a second: his name, his colours, the
size of the door, and how well it hears the doors around it. Wi-Fi power saving stays on: the radio listens for 20 ms
in every 100, at the moment the home Wi-Fi's access point wakes everyone, and the hellos go out in that moment. Doors on
another access point of the same Wi-Fi get each hello as a short burst. A door also says hello on the home Wi-Fi every
5 seconds, so doors that can't reach each other by radio still know they share the Wi-Fi (but not how far apart).

Two doors are *near* when the signal both ways stays strong for a few seconds, and *far* again when it stays weak for
a little longer (the gap stops it flickering). The door with the lower id decides for the pair, the other one answers;
a door never says yes to a door it doesn't hear well itself, so a stranger far away can't claim to be next to it.
With three or more, near pairs join into a group with the lowest id leading. All of this is in `include/radio.h`.

His page lists the doors he hears, with a switch to turn it all off (then the door sends nothing and listens to
nobody). Strangers' doors take part too: what goes out is his name, his colours and the door's size, never the time,
the Wi-Fi's name, or anything about the people at home. `http://peeker.local/friends` gives the details as JSON.

## Visits

When two doors are near each other, the elves visit. One of them finishes what he is doing, runs to his round window,
walks up to the glass and steps down out of sight; the front door swings open onto the snowy yard (the porthole is
its window) and closes on a house without him, where only the cat stays. A moment later the friend's door opens the
same way, and both elves come up from under its window: the guest in his own colours. They wave, then dance, play
ball or tag, or build something together, which stays by the host's Christmas tree. After two to four minutes the host
sees him off and he comes home the same way.

- It starts by itself: the first visit two to five minutes after two doors have come near, then every 8 to 20
  minutes, never within a quarter of an hour of bedtime. His page has a switch for it and, next to a friend who is
  near, a button to send him over now.
- An elf is never on two doors at once and never lost. If the doors are carried apart, switched off or unplugged in
  the middle of a visit, the guest goes home: at once if his host can still say so, otherwise within about a minute.
- Both doors need firmware 2.0 and the 2.0 house. A door with older firmware is never asked.
- What goes out by radio for it: which door is visiting which. Never a reason for a "no", never the bedtime.

How it works inside (timeline, door swing, radio messages, the rules that keep an elf from being lost):
[VISITS.md](VISITS.md).

## Serial commands

Over USB at 115200 baud:

| Command | What it does |
|---|---|
| `peek` | he comes to the porthole now |
| `stay` / `away` | he comes to the porthole and stays there / goes back |
| `act <n>` | his next activity: 0 calendar, 1 hot chocolate, 2 TV, 3 meal, 4 tree, 5 wave, 6 window, 7 ball, 8 toy car, 9 sofa, 10 run about, 11 bed, 12 hide, 13 seek, 14 read, 15 draw |
| `gap <s>` | seconds between his visits to the porthole (240 to start with, at least 10) |
| `rot <0..3>` | turn the picture in quarter turns |
| `fps` | frame rate and draw times |
| `bars` | red, green, blue and white, to check the screen |
| `wifi <name> <password>` | set the Wi-Fi and restart (for a name with spaces, use the setup page) |
| `forget` | forget the Wi-Fi and restart into setup |
| `look <outfit> <cat> [name]` | his clothes (0-7), his cat (0-5) and his name |
| `friends` / `friends on` / `friends off` | the Peekers it hears (JSON), or switch the radio link on or off |
| `visit` / `visit <id>` / `visit end` | what is going on with visits; send him to that door now (its id: 12 hex digits, see `friends`); see the guest off |
| `info` | version, Wi-Fi, address, clock, free memory and the setup hotspot's password |
| `hello` | one line for the web installer: version, which screen, and whether it is waiting for setup or on the Wi-Fi |

## Web addresses

`http://peeker.local/info` (or `peeker-xl.local`) returns the same kind of thing as `info`, as JSON. For visits:
`/visit?on=0` or `1` (the switch), `/visit?to=<id>` (send him over now), `/visit?end=1` (see the guest off).
`/shot` (with the update password, as `X-Token`) returns the picture on the screen as raw RGB565, for checking a
door from a computer.
