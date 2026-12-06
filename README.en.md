# AC Fight Scores

Native OBS Studio plugin that shows **UFC fights live**: the fight scoreboard with each fighter's photo and flag, the face-off, the full card, each round's key moments and a countdown to the next event. Made for reaction streams: your audience follows the night through data, without the footage.

[Español](README.md)

## Features

- **Organization → Fight**: UFC and PFL. The list groups fights by event, main event first.
- **Live now**: "🔴 Live now (all organizations)" lists only the fights on right now, between rounds too.
- **Fixed or automatic**: pick a fight, or "Automatic" to follow the card: the fight on now and, once it ends, the next one; after the main event, its result for a few hours, then the next event.
- **5 sources**, each separate under "Sources → +": Fight scoreboard (6 designs, red and blue corners, round and clock, result such as "KO/TKO · R2 · 4:58"), Face-off (photos, flags, records, weight class; the winner and method at the end), Fight card (every bout with weight class, time or result), Fight moments (knockdowns, takedowns and submission attempts per round, with counters) and Next event (date, countdown and the main event).
- **Linked sources**: change the fight in one source and every linked one follows.
- **Replay dock** (**View → Docks → UFC · Replays**): go back to any moment of the fight (knockdowns, takedowns, submission attempts, the start and end of each round, the finish) and the linked Fight scoreboard and Fight moments go back to it with the round it fell in and a "REPLAY · R2" mark. First, previous, replay, next and "LIVE" buttons; a round bar with the key moments (click a round); All, Knockdowns, Takedowns and Submissions filters; automatic replay of every knockdown and submission attempt (back to live after 12 s); hotkeys in **Settings → Hotkeys**; and the Ko-fi support button. The data provider gives no clock per moment, so moments are placed by round.
- **Updates itself** and shows what each version brings.

## Install

Download your platform's file from [Releases](https://github.com/alejox/alejox-obs-fight-scores/releases) and follow `INSTALL.txt`. Then in OBS: **Sources → + → UFC · …**.

## Data

Fighters, photos, flags, records, times, results and the round-by-round log come from ESPN's public API; no key or account needed. The API is unofficial and may change without notice.

ESPN publishes no per-fight strike stats, so there is no strike count; moments are what ESPN logs (knockdowns, takedowns, submission attempts). For the PFL, ESPN gives the fighters and the winner but not the method or moments, so the result reads "FINAL". Boxing, Bellator and other promotions have no usable ESPN data.

Is it useful? [Buy me a coffee on Ko-fi](https://ko-fi.com/alejoxcode).

GPL-2.0, like OBS Studio.
