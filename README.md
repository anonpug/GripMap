# Grip Map for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

**A live g-force circle on your car's own screen**, with your best corner, hardest braking and best launch. It also has an outline of your grip, a history of your sessions and a page on your phone.

[Install](#install) · [The first drive](#the-first-drive) · [Use](#use) · [On your phone](#on-your-phone) · [Changelog](CHANGELOG.md)

<img src="docs/assets/live.png" alt="Grip Map in a right turn: 0.71 g, the dot and its trail on the circle, and the best of the session" width="960">

> **Tried in one car so far**, with NBT Evo: version 0.2.1 worked there as far as its owner can tell. 1.0.0 has clearer screens and fixes, checked on a computer. Other cars may send their g-forces differently or not at all: the sensor check on the first drive finds out.

*Previews of the iDrive screens with made-up numbers, not in-car photos.*

**Live** · The dot goes the way you are pushed: up when braking, down on the gas, left in a right turn and right in a left turn. The trail is where it has been. The thin line is the grip outline: it goes around the strongest forces of the session in every direction.

**Best moments** · Of this session, or of all time.

<img src="docs/assets/best.png" alt="Best corner, hardest braking and best launch with the speeds and times around them" width="960">

**Sensor check** · What the car sends, and whether it fits the way the car moves. In **Settings**.

<img src="docs/assets/check.png" alt="The sensor check: raw readings, new readings per second, and checks against the speed and the GPS" width="960">

**History** · Your last 40 sessions. Yellow numbers are from before the sensor check had passed.

<img src="docs/assets/history.png" alt="Five sessions with their dates, best corner, braking and launch in g, and minutes" width="960">

## Install

Grip Map runs in [NBT Manager](https://github.com/NBTFoundry/manager) and opens from its **App Manager**. It is in [NBTFoundry's community catalog](https://github.com/NBTFoundry/community-apps): install it from the **Apps** tab of the NBT Manager phone app. You can also [build and sign your own](docs/development.md).

- **NBT Evo (iDrive 6):** the released package is for this unit.
- **Original NBT (Intel x86):** only by building it yourself. It has not run in such a car, and NBT Manager's own support for this unit is in beta.

The catalog's package and one you signed yourself have different keys, so neither updates the other. Uninstalling one erases its bests and sessions.

**Allow car data when NBT Manager asks:** without it there are no g-forces. The phone screen is optional.

## The first drive

Nobody has written down what BMW's g-force readings mean, so Grip Map checks them itself:

- **Gas and brake:** what the readings add up to over a few seconds has to be the change in the car's speed. This also tells the unit.
- **Left and right:** what they add up to in a turn has to be the angle the GPS saw the car turn.

Drive a normal trip with Grip Map open, with a few stops and turns. **Settings** shows when the sensor check has passed. Until then the circle works, but no best counts for all time.

## Use

Every button works at any time, also while the car moves. Leave them to a passenger then, and keep your eyes on the road.

- **Best** shows the best moments and **History** the last sessions. **Reset** ends the session and starts a new one, after a second press within ten seconds.
- **Settings** has the accent color, mph or km/h, the outer ring (1.2 g, or 0.6 g for everyday driving), words around the circle (off as installed) and left and right, in case it calls a right turn a left one. The **Sensor check** is there too.
- **BACK** goes back one page, and from the circle it closes the app. One press is enough. Holding it closes from any page. **OPTION** opens Settings.
- **The number keys** stay your iDrive favorites while Grip Map is open, from NBT Manager 0.57.

## In the cluster or head-up display

Experimental, and not tried in a car yet. It needs NBT Manager 0.54.0 or later and a car that NBT Manager can draw in.

1. While parked, choose your car in NBT Manager under **Settings → Display → HUD / KOMBI**.
2. In Grip Map, press **Settings → Cluster and HUD** until it says the look you want. Yellow means that the car's display takes no drawings just now.

| Look | What it shows | Updates a second |
| --- | --- | --- |
| Grip outline | The dot, and lines between this session's best left, launch, right and braking | about 3 |
| Ring | The dot in the outer ring | about 2 |
| Crosshair | The dot on a cross | about 5 |
| Pointer | A line from the middle to the dot | about 4 |
| Number | The total force in g | 2 to 3 |

The rates are estimates for an F30, from NBT Manager's code: it sends such a display one command at a time, and every line costs three. It shows only while Grip Map is on the car's screen, and turn directions come first.

## On your phone

Open **Grip Map → Phone page** in the NBT Manager phone app. It shows the bests, the sessions and the sensor check while Grip Map is on the car's screen. It is view only. While iDrive shows another screen, the phone keeps the last page, and the time at the top says of when it is.

## Good to know

- **Use it on a closed course.** Tires have less grip on a public road than you think.
- **It records only while it is on the screen.** NBT Manager pauses an app when iDrive takes over.
- **One odd reading is no best.** Two readings in a row have to reach it. Readings above 2 g are left out.
- **A launch starts from a standstill.** Speeding up while rolling is not one.
- **It reads four values:** the acceleration, the speed, the car's clock and the GPS heading, not your position. The heading is also all the debug log writes of the GPS. Your bests stay on the head unit.
- **It sends the car one thing at most:** the drawing for the cluster or head-up display, if you switch that on. NBT Manager calls this permission **send car commands**.
- **Some cars send no forward reading.** The dot then uses the change in speed, which is rough, and braking and launches do not count for all time.

[Build and package](docs/development.md) · [Test in the car](docs/car-test.md) · [Changelog](CHANGELOG.md) · [Credits and licences](legal/README.md) · [License](LICENSE) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
