# Test in the car

For a car that Grip Map has not been tried in. Take photos only while parked, or have a passenger take them.

1. **Parked.** Install the package, allow car data, open Grip Map, then **Settings** and **Sensor check**. Take a photo. *Sideways* and *Forward* should be near 0 on level ground. "none" means that the car does not send that reading.
2. **A normal trip**, with Grip Map on the screen: at least three full stops and six turns at junctions. No hard driving is needed.
3. **Parked again.** Open **Sensor check** and take a photo. It answers everything that is open:

| On the page | What it decides |
| --- | --- |
| New readings | How smooth the circle can be. It shows the last ten seconds and can fall to 0 while parked, as an unchanged reading may not be sent again |
| Longest gap | Whether a short peak can be missed |
| Gas and brake | The unit, and that the dot goes up when braking |
| Left and right | That the dot goes left in a right turn, the way you are pushed |

4. **Best** has a plausible corner, braking and launch: usually 0.2 to 0.5 g in traffic.
5. The buttons work while the car moves, too: have a passenger open **Best** and go back.
6. Close the app and open it again: the all-time bests and the settings are still there.
7. **History**: the drive is listed with the right date and time.
8. In the NBT Manager phone app, **Grip Map → Phone page** shows the same bests, and under *Sensor check* the same results as the car.
9. **Cluster or head-up display.** While parked, choose the car in NBT Manager under **Settings → Display → HUD / KOMBI**, then choose a look under **Cluster and HUD** in Grip Map's Settings. Yellow means that the display takes no drawings. Try all five looks. Note where they appear, whether they flicker, and how far they lag behind the circle on the screen. Then start route guidance: the turns must take over. Close Grip Map: the drawing must go.
10. **BACK and number keys.** Press BACK on the circle, once short and once about a second long: both must close the app. With NBT Manager 0.57 or later, press a number key with a favorite while Grip Map is open. Then open Grip Map with two quick pushes on its entry: it must come up on the circle, with nothing pressed.

With the package's debug log switched on, the log has a line every ten seconds with the raw acceleration, the GPS heading, their rate, both checks and the slowest frame.
