# Grip Map for iDrive

> **Warning: installing or modifying this software can brick your head unit. Recovery may require professional service or replacement, at your expense. Provided AS IS; use at your own risk, subject to applicable law.** [Read the risk and liability disclaimer](DISCLAIMER.md).

**A live g-force circle on your car's own screen**, with your best corner, hardest braking and best launch.

<img src="docs/assets/live.png" alt="Grip Map in a right turn: 0.71 g, the dot and its trail on the circle, and the best of the session" width="960">

> **Not yet run in a car.** Whether your car sends its g-forces to iDrive, how often and in which unit is exactly what this first version finds out. The pictures show made-up numbers.

**Best moments** · Of this session, or of all time.

<img src="docs/assets/best.png" alt="Best corner, hardest braking and best launch with the speeds and times around them" width="960">

**Test** · What the car sends, and whether it can be trusted.

<img src="docs/assets/test.png" alt="The test page: raw readings, new readings per second, and checks against the speed and the GPS" width="960">

**History** · Your last 40 sessions, under **Best**. Yellow numbers are from before the readings had passed the checks.

<img src="docs/assets/history.png" alt="Five sessions with their dates, best corner, braking and launch in g, and minutes" width="960">

**The outline** on the circle goes around the strongest forces of the session in every direction.

**On your phone** · The NBT Manager phone app shows the bests, the sessions and the test results while Grip Map is open in the car: **Grip Map → Phone page**. It is view only and says of when it is.

## The first drive

Nobody has written down what BMW's g-force readings mean, so Grip Map checks them itself:

- **Gas and brake:** what the readings add up to over a few seconds has to be the change in the car's speed. This also tells the unit.
- **Left and right:** what they add up to in a turn has to be the angle the GPS saw the car turn.

Drive a normal trip with Grip Map open, with a few stops and turns. Then park and open **Test**. Until the checks have passed the circle works, but no best counts for all time.

## Use

The car has to stand still for the buttons to work. While it moves there is only the circle.

- **Reset** ends the session and starts a new one, after a second press. **Best** shows the best moments and leads to the **History**. **Test** is the page above.
- **Settings** has the accent color, mph or km/h, the outer ring (1.2 g, or 0.6 g for everyday driving) and left and right, in case the dot goes the wrong way.
- **BACK** goes back, and from the circle it closes the app. Holding it always closes. **OPTION** opens Settings.

## Good to know

- **Use it on a closed course.** Tires have less grip on a public road than you think.
- **It records only while it is on the screen.** NBT Manager pauses an app when iDrive takes over.
- **One odd reading is no best.** Two readings in a row have to reach it. Readings above 2 g are left out.
- **A launch starts from a standstill.** Speeding up while rolling is not one.
- **It reads four values:** the acceleration, the speed, the car's clock and the GPS heading, not your position. It sends the car nothing, and your bests stay on the head unit.
- **Some cars send no forward reading.** The dot then uses the change in speed, which is rough, and braking and launches do not count for all time.

[Build and package](docs/development.md) · [Test in the car](docs/car-test.md) · [Changelog](CHANGELOG.md) · [Credits and licences](legal/README.md) · [License](LICENSE) · [Disclaimer](DISCLAIMER.md)

Not affiliated with or endorsed by BMW AG. BMW, iDrive and NBT are trademarks of BMW AG.
