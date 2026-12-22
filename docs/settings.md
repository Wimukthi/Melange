# Settings and colour schemes

[Documentation](README.md) › Settings and colour schemes

**Edit › Settings** opens the settings, drawn inside the window. Every change takes effect and is saved at once; there
is no OK button to forget.

![The Drawing page of the settings](images/settings-drawing.png)

## Schemes

Seventeen colour schemes: **Midnight** (built in), Amber CRT, Blueprint, Catppuccin, Dracula, Graphite, Gruvbox, High
Contrast, Ivory, Monokai, Nord, Paper, Phosphor, Solarized Dark, Solarized Light, Synthwave and Tokyo Night. Click one
to use it.

| | | |
|:---:|:---:|:---:|
| ![Paper](images/scheme-paper.png) | ![Nord](images/scheme-nord.png) | ![Amber CRT](images/scheme-amber-crt.png) |
| Paper | Nord | Amber CRT |
| ![Solarized Light](images/scheme-solarized-light.png) | ![Synthwave](images/scheme-synthwave.png) | ![Blueprint](images/scheme-blueprint.png) |
| Solarized Light | Synthwave | Blueprint |

## Colours

Every colour of the circuit, the graphs and the window can be changed on top of a scheme, with a colour square or as
`RRGGBB`, and put back. The result can be saved as a scheme of your own. Schemes are plain `.ini` files in the
`schemes` folder beside the program (your own, for an installed Melange, in `%LOCALAPPDATA%\Melange\schemes`), so they can be
shared and edited. Every scheme that comes with Melange is checked
by a test for enough contrast between text and background.

## Drawing

| Setting | Choices | Default |
|---|---|---|
| Grid | dots, lines, crosses, none | dots |
| Wire thickness | 1 to 6 px | |
| Trace thickness | 0.5 to 5 px | |
| Glowing traces | a soft glow around the scope's traces, as on a real screen | |
| Wires show their voltage | colour by voltage while running | on |
| Moving current dots | dots move with the current while running | on |
| Speed of the dots | 0.1 to 5; 1 is the usual speed | 1 |
| Names of parts | R1, C2, … beside the parts | on |
| Values of parts | 10 kΩ, 100 nF, … beside the parts | on |
| Palette size | Normal, Compact, Icons only | Normal |
| Exports and prints | for paper, or as on the screen | for paper |

## Editing

| Setting | What it does |
|---|---|
| At the start | open an example, the last circuit, or an empty sheet |
| One part at a time | go back to Select after placing a part, instead of placing the same part again |
| Zoom per wheel notch | how much one wheel notch magnifies |
| Keep a backup | saving keeps the previous file as `NAME.ohm.bak` |
| Library folders | more folders of `.lib` files, separated by `;` ([libraries](parts.md#your-own-libraries)) |

## Simulation

| Setting | What it does |
|---|---|
| Run at once | a circuit runs as soon as it is opened |
| Time step of a new circuit | the live simulation's step for new circuits |
| Time base of a new circuit | the scope's time per division for new circuits |
| Numbers of every trace | under the scope: the minimum, maximum, peak to peak, mean and frequency of each trace (on at first) |
| Results kept | how many analysis runs are kept |

## Updates

| Setting | What it does |
|---|---|
| Look for updates | asks GitHub now and then whether there is a newer version |
| Days between looks | 1 to 90 |
| From | the GitHub repository whose releases are the updates |

Updates are looked up in the background, over https only, and nothing about you is sent. Nothing is downloaded until
you press **Install**, and the installer only runs when its SHA-256 matches the one the release gives, checked again
right before it starts. Windows asks for administrator rights then, unless it is set not to.

## Keys of AI services

A key you enter in the [New component window](components.md#with-an-ai-service-or-a-model-on-your-pc) is in none of Melange's files. Windows keeps it, for your
account on this computer: you find it in Windows' **Credential Manager**, under *Windows Credentials*, as `Melange:` and the service's address.
**Forget** in the window removes it.

## Where settings live

Settings are kept in **`Melange.ini`**. For an installed Melange it is in `%LOCALAPPDATA%\Melange`, because programs
cannot write in Program Files; any other copy, one you built or put on a USB stick, keeps it beside the program (or in
that folder too, if its own cannot be written). It is a plain text file. A value that cannot be read keeps its default. The same file remembers the palette's
folded groups and recent parts, and the last circuit.

It also keeps the window's size and position and the docked or undocked panels.

Your own examples go in `Documents\Melange\Examples` and your own libraries in `Documents\Melange\Libraries`.
