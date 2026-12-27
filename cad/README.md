# Parakh Rover: body cover and camera mast

`stl/` is ready to slice, already in print orientation. `step/` is for editing in CAD, and those files line up when imported together. `renders/` has pictures.

## Printing

No supports on anything. PETG or ASA is the right material: black PLA can soften in Dubai sun. Don't use carbon-filled filament for the head, because it blocks WiFi.

| File | Size (mm) | Weight | How it prints |
|---|---|---|---|
| `test_display_slot.stl` | 64 × 18 × 44 | 8 g | Optional. Same slot and wall as the cover, so it proves the display fits |
| `body_cover_one_piece.stl` | 185 × 265 × 67 | 251 g | Top face down. Needs a bed over 265 mm |
| `body_cover_split_front.stl` + `_rear.stl` | 185 × 144 × 67 each | 250 g total | For smaller beds. Dovetailed; glue with CA, then sand the seam |
| `mast.stl` | 70 × 28 × 99 | 25 g | Upright, with a brim. At least 4 walls, so it's strong at the base |
| `head_shell.stl` | 50 × 50 × 37 | 28 g | Face down, for a smooth face and round holes |
| `head_back.stl` | 50 × 50 × 31 | 15 g | Flat on its outside face, rails up |

Weights assume solid fill, since the walls are thin enough to be solid anyway.

## Assembly

You need 8 M3 × 6 screws. They thread into the plastic, so stop as soon as they're snug.

**Mast and head**

1. Undo the old mast's two bolts and keep them for the new one.
2. Open up the lid's wire hole under the mast to about 8 mm, enough for six wires.
3. Thread 6 jumpers up through the mast from the plate end: 4 for the HC-SR04 and 2 for the camera.
4. Plug the 4 jumpers onto the HC-SR04. Slide it straight into the head from the back, with its plugs running along the slot in the floor, until the cans poke through the eye holes.
5. Sit the head on the mast's flange and fix it with 4 screws from underneath.
6. Plug the other 2 jumpers onto the ESP32-CAM's 5V and the GND next to it.
7. Slide the ESP32-CAM up into the rails on the back plate, SD-card end first, with the lens facing away from the plate. It stops at the top of the rails.
8. Fit the back plate with 4 screws. The lens goes into its funnel and the tab fills the floor slot.
9. Feed the wires through the lid and bolt the plate down.

**Cover**

1. Press the display in from outside the rear wall until its clips catch, wires on your left as you look at it. That way the digits read the right way up. Leave enough slack in its wires to lift the cover.
2. Lower the cover straight down over the head and rack. The ribs inside make it snug. If it's too tight, shave them with a knife. For rough ground, add a little Velcro on the lid's raised frame.
3. Park the two XT60 ends just inside the arch on the rover's right side, which is your right when you're looking at the display. Plug them together to switch on.

Your board is the AI-Thinker type, so flash `firmware/prebuilt/cam-ai-thinker-esp32cam.bin`, or select `CAMERA_MODEL_AI_THINKER` in `config.h`. The board is mounted SD-card end up, so if the picture is upside down, flip `CAM_VFLIP` and `CAM_HMIRROR`.

## Design decisions

- **Head layout:** the camera board sits behind the ultrasonic sensor instead of on top of it, which is what makes the head a compact 50 × 50 mm box. The lens looks out through a funnel so nothing blocks its view.
- **Camera tilt:** 10° up, set by `CAM_TILT`. With a roughly 50° tall view, it sees from 15° below level to 35° above.
- **Rack clearance:** the mast's stem and collar stay in front of the rack at any height. The head's back only overlaps the rack's path above 95 mm over the lid, and the rack sits at about 47 mm in the photos, so it could rise another 47 mm first. The servos only move it about 53 mm in total, and it needs most of that to go down into the soil.
- **Flash LED:** it's now behind the HC-SR04, so `?flash=1` won't light the scene. Everything else about the camera is unaffected.
- **WiFi:** the ESP32-CAM's antenna is at the bottom of the board, near the HC-SR04 and the wires, which costs some range. Joining the rover's hotspot from 20 cm away is no problem, but expect less range on a phone hotspot.
- **Display position:** it's as high as it can go. The slot's top is 1.5 mm under the lid, so it now spans 17.5 to 43.5 mm below the lid's top. It also sits centred on the rear wall.
- **XT60 arch:** 52 mm wide and 30 mm tall, open at the wall's bottom edge. It's in the rear half of the side because the tray has no side wall there. Flip `XT60_SIDE` to move it to the other side.
- **Sizes:** 180 × 260 is treated as the lid's size, so the cover's inside is 181 × 261 and its outside is 185 × 265. The 65 mm is measured down from the top of the lid, plus the 2.4 mm top plate.
- **Rear corners:** both are trimmed up by 17 mm. The link bar sits right behind the rear wall and rises when a rocker pivots, so a full-height wall could block the suspension.

## Changing the design

```
python3 -m pip install cadquery trimesh rtree
python3 build_parts.py      # regenerates stl/ and step/
python3 check_fit.py        # collisions, fitting the boards, rack travel, suspension, camera view, supports
```

All dimensions are at the top of `build_parts.py`.
