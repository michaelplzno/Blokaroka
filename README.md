# Blokaroka

**[Get Blokaroka free on the Microsoft Store](https://apps.microsoft.com/detail/9n1chd6cdjdc?cid=github)** · [Explore the community train](https://blokaroka.com/?t=github) · [Report a bug](https://github.com/michaelplzno/Blokaroka/issues/new?template=bug.yml) · [Compiling guide](COMPILING.md)

Blokaroka is a **free, open-source** desktop toy by Silverware Games. Build a tower beside your work, scatter colorful bloks across your monitors or turn gravity off and let them float. Play offline without an account. The [GPL v2 license](LICENSE) and source are here for anyone to inspect and improve.

![Taskbar Express carrying a rocket and a duck past a village of bloks](packaging/store/taskbar-express.png)

## How to play

- Left-drag a blok to move it. Snap two pieces together and drag the connected build.
- Right-drag to split a construction. Use the taskbar controls for colors, gravity, saving and loading.
- Press Escape to close the current menu or dismiss a train. During ordinary play it saves your layout and exits.

## How to report a bug

1. [Check known issues](https://github.com/michaelplzno/Blokaroka/issues). If someone has reported the same problem, add your details there.
2. [Open a bug report](https://github.com/michaelplzno/Blokaroka/issues/new?template=bug.yml). Give it a specific title, such as “Duck disappears when dropped on a second monitor”. Tell us what you did, what you expected and what happened.
3. Include your Blokaroka and Windows versions, or your browser for website issues. For display bugs, mention monitor scaling. For train bugs, a public car number helps.

**GitHub issues are public.** Crop screenshots to hide personal information. Never attach a private train ticket, sign-in code or personal save file.

To flag an inappropriate creation, use **Report a car** below the [community train](https://blokaroka.com/?t=github#report). Select a reason and send the report to the reviewers.

## What's new in 1.3.4

**Wake up to your builds.** Blokaroka pauses physics while your PC sleeps or the screen is off. When you wake it up, the game gives your monitors time to reconnect before moving any builds.

**Stuck together?** If two separate builds overlap for two seconds, they wiggle and spring apart with a flash of sparks. The smaller build gets first pick of nearby open space. Connected bloks stay together.

## Taskbar Express

Calling the train from your desktop requires **1.3.0** or later. You can browse the [train](https://blokaroka.com/?t=github) in a browser even without installing the game.

**Call the train.** Click the railway signal above the taskbar. Up to five community builds pass by. Grab one directly from a moving car. The shared car stays on the train. Watching a ride leaves your layout alone. Without a connection the signal can bring the bundled examples.

**Take a practice ride.** Drag a connected build to the striped flatcar. The lamps turn green if it fits. Let go to send it around once. It comes back to your desktop unless you grab it first.

**Share deliberately.** Hold Shift at green lamps until the sign says “Release for public review”, then release the mouse. The build leaves your desktop. Only its colors, pieces and connections go to review. An approved creation gets a numbered car that anyone can see and copy. Read the [sharing rules](https://blokaroka.com/?t=github#policy).

**Keep your private ticket.** Before sending, the game saves the build and its ticket under `%LOCALAPPDATA%\Blokaroka\TrainTickets`. Ctrl-click the signal and choose the ticket to grab a local copy again, even offline. Drop the ticket on the [loading platform](https://blokaroka.com/?t=github#build) to check status, retry a lost reply, get the approved link or withdraw. Anyone with your ticket can withdraw that creation. If delivery fails, the build returns. Check the ticket before sending again.

**Export a copy.** In the taskbar controls, choose **Taskbar Express → Export train car**, then click a blok. This saves one connected build as JSON without uploading it. A car fits 16 bloks across by 12 rows. The hub can preview the JSON before you send it.

**Listen for the bell (1.3.2 and later).** While the signal is visible, it checks the public train about once a minute. The first check is quiet. The lamp stays gold until you call the train. A rush of arrivals gets at most one chime every 15 minutes. The game remembers arrivals on this PC, so you can catch up after a break.

Right-click the signal to hide it and pause checks. **Call the train** in the taskbar controls brings it back after the visit. To keep the signal but stop background checks, uncheck **Taskbar Express → New car alerts**. **Call earlier cars** and **Choose a car number or display** let you explore longer trains.

## Changes in earlier releases

- **1.3.3** let you keep dragging after a snap, pick up builds over a crowded desktop and start with more space between rows.
- **1.3.2** added a station bell and a gold signal for new community creations.
- **1.3.1** made dragging smoother on large desktops and falling bloks more consistent across frame rates. See the [rendering and physics measurements](RENDERING.md).
- **1.2.0** improved high-DPI rendering, snapping near the taskbar, and collisions during fast drags.
- **1.1.1** fixed falling bloks at monitor corners.
- **1.1.0** added multi-monitor layouts, improved desktop input and introduced Windows packaging tests.
- **0.2.x** introduced the Box2D 3.1 build, gravity controls and attachment fixes.

## Contributing

See [COMPILING.md](COMPILING.md) for setup, tests, a guide to the code and Windows packaging.
