# Changelog

## 1.1.3

- **A car that stands on a hill says Standing still.** It said Braking or Speeding up, and on a steep hill it drew over the last drive's trail.
- **Hard braking at the bottom of a long hill is no longer missed**, and the time of a best launch or braking stops where the speed stops changing. On a hill it could run on for half a minute.
- **The time of a session starts when the car first moves.** Standing with the app open before a drive counted as driving.
- A note on a wide screen no longer splits a number such as 1.2 g over two lines.
- A speed or clock left over from before Grip Map started is no longer taken for the present one. It could date a drive wrongly, count parked time as driving, or set the sensor check back.
- **Pushing twice on Grip Map's entry in iDrive no longer presses a button as it opens.** The second push opened Best, or changed the setting the knob was on. Presses that waited while iDrive had the screen are dropped too.

## 1.1.2

- Built with version 0.29.2 of the SDK. The SDK waits its full time again, so the app is no longer woken early while nothing happens.
- The SDK counts a firm press of BACK itself now, so Grip Map's own fix for that is gone. A lost controller connection still never counts as a press.
- Without permission for car data, the circle says how to allow it.

## 1.1.1

- **One press of BACK leaves the app** from the circle, and goes back one page elsewhere. A press between 0.4 and 1.4 seconds did nothing, so BACK seemed to need a hold.
- **The number keys stay your iDrive favorites** while the app is open. This needs NBT Manager 0.57.
- **The debug log writes only the heading of the GPS record.** It wrote the whole record, which also has the altitude, and people attach logs to public issues. The log is off unless you switch it on in NBT Manager.

## 1.1.0

Not released in the catalog: 1.1.1 has all of it.

- **G-forces in the instrument cluster or head-up display**, off by default: **Settings → Cluster and HUD**, with five looks: Grip outline, Ring, Crosshair, Pointer and Number. Experimental, and not tried in a car yet. It needs NBT Manager 0.54.0 and its new permission to send car commands, which Grip Map uses only for this drawing.
- **The dot goes the way you are pushed:** up when braking, down on the gas, left in a right turn and right in a left turn. It was the other way round. The numbers, bests and history are the same.
- **A bigger circle without words around it.** **Settings → Circle labels** brings back brake, gas and the turns.
- The session's bests say Left turn and Right turn.
- Built with version 0.26.0 of the SDK.

## 1.0.0

- **Clearer screens:** Best, History, Reset and Settings under the circle, and the knob starts on Best, not on Reset. Gas and brake stand above and below the circle.
- **Test is now Sensor check**, in Settings, which also shows whether it has passed. The circle's page says what is missing until then.
- Going back puts the knob where it was.
- In the History, a button that has nothing to do is dimmed.
- The length of a session is the time driven, the same in Best and History. It no longer grows while the speed is missing.
- Sensor check shows the right number of new readings a second. It showed up to a tenth too few.
- The History starts at the top again when it gets shorter while it is open.
- Left and right set by hand is no longer called a mismatch while the other check still runs.

## 0.2.1 (not released)

- The buttons and all pages work while the car moves. Nothing is locked any more.
- What asks for a second press forgets the first one after ten seconds.

## 0.2.0 (not released)

- **Grip outline:** a line around the strongest forces of the session in every direction.
- **History:** the last 40 sessions with date, corner, braking, launch and length, under Best.
- **Reset asks once more** before it ends a session.
- **Phone page:** the bests, the sessions and what Test found, in the NBT Manager phone app. View only.
- A reading that stops coming on the road is no longer shown as current.
- Half a reading, or one worked out from the speed, is called that beside the number.
- A damaged file that cannot be set aside is never written over.
- While the display takes no frame, no button but BACK works.
- Test tells left and right set by hand from a match with the GPS.
- Reads the car's clock, for the dates.

## 0.1.1 (not released)

- The left and right check copes with a GPS that lags by a few seconds.
- Setting off backwards, standing on a hill or a pause of the app no longer count as braking or launch.
- Rough numbers worked out from the speed can no longer become all-time bests.
- Changing Left and right also swaps the all-time turns.
- A direction that later drives clearly contradict is corrected.
- The buttons stay locked when the speed stops coming while driving.
- Parked, the circle no longer trembles, and the trail draws faster.

## 0.1.0 (not released)

- First test version: live circle, best moments, settings, and a page that checks the car's g-force readings against its speed and the GPS. Not yet run in a car.
