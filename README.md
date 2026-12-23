# Blokaroka

**[Get Blokaroka free on the Microsoft Store](https://apps.microsoft.com/detail/9n1chd6cdjdc?cid=github)** · [Explore the community train](https://blokaroka.com/?t=github) · [Report a bug](https://github.com/michaelplzno/Blokaroka/issues/new?template=bug.yml) · [Compiling guide](COMPILING.md)

Blokaroka is a **free, open-source** desktop toy by Silverware Games. Build a tower beside your work, scatter colorful bloks across your monitors or turn gravity off and let them float. Play offline without an account. The [GPL v2 license](LICENSE) and source are here for anyone to inspect and improve.

![Blokaroka on Windows](Blokaroka.PNG)

## How to play

- Left-drag a blok to move it. Snap two pieces together and drag the connected build.
- Right-drag to split a construction. Use the taskbar controls for colors, gravity, saving and loading.
- Press Escape to close the current menu. During ordinary play it saves your layout and exits.

This branch contains the 1.2.0 desktop game. You can [browse the Taskbar Express](https://blokaroka.com/?t=github) in your browser. Calling the train from your desktop requires Blokaroka 1.3.0 or later.

## How to report a bug

1. [Check known issues](https://github.com/michaelplzno/Blokaroka/issues). If someone has reported the same problem, add your details there.
2. [Open a bug report](https://github.com/michaelplzno/Blokaroka/issues/new?template=bug.yml). Give it a specific title, such as “Duck disappears when dropped on a second monitor”. Tell us what you did, what you expected and what happened.
3. Include your Blokaroka and Windows versions, or your browser for website issues. For display bugs, mention monitor scaling. For train bugs, a public car number helps.

**GitHub issues are public.** Crop screenshots to hide personal information. Never attach a private train ticket, sign-in code or personal save file.

To flag an inappropriate creation, use **Report a car** below the [community train](https://blokaroka.com/?t=github#report). Select a reason and send the report to the reviewers.

## Changes in earlier releases

- **1.2.0** improved high-DPI rendering, snapping near the taskbar, and collisions during fast drags.
- **1.1.1** fixed falling bloks at monitor corners.
- **1.1.0** added multi-monitor layouts, improved desktop input and introduced Windows packaging tests.
- **0.2.x** introduced the Box2D 3.1 build, gravity controls and attachment fixes.

## Contributing

See [COMPILING.md](COMPILING.md) for setup, tests, a guide to the code and Windows packaging.
