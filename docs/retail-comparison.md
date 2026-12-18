# Comparing OpenMK4 with retail

How to put the standalone engine next to the unmodified 1998 CD `MK4.EXE`
(SHA-256 `45791cdf…40f5`) frame for frame, and what the first comparison
found (Vespera, 17 December 2026).

## Capturing retail frames

The hook (`src/hook/trace.c`) can save the exact frames the game presents:

- `OMK4_SHOT_DIR` names a folder; `OMK4_SHOT_FRAMES` lists frame numbers
  (`g_frameCounter` `0x007AD810`) as `N`, `A-B` or `A-B/step` items, e.g.
  `100-1200/10,1185`. Each selected frame is written as `shot_<frame>.bmp`.
- Renderer 4 (GDI) frames are taken from `SetDIBitsToDevice` (GDI32 IAT
  `0x004D0030`, called by `Renderer4_PresentFrame` `0x004B1D50`).
- Renderers 2 and 5 (DirectDraw) are taken just before
  `IDirectDrawSurface::Flip` (vtable +0x2C) on the primary surface at
  `0x0058A718` (renderer 2) or `0x0058A7CC` (renderer 5), by copying the back
  buffer (`0x0058A71C` for renderer 2) through its GDI DC. With no `Config`
  value in the registry the CD build picks renderer 2 at 640×480.
- `OMK4_LOG_FOPEN=1` logs every `FSYS_fopen` and `FSYS_fload` with its frame
  number, which shows the asset each screen loads.

Capture does not change what the game does: with shots and asset logging on,
the Arcade and Versus traces still hash to `bf5ff831…` and `08ed60cb…`
([traces.md](traces.md)).

```sh
python3 tools/record_original_traces.py \
    --install /mnt/e/OpenMK4-work/install \
    --cue "/mnt/e/OpenMK4-work/cd/image/Mortal Kombat 4 (USA).cue" \
    --out-dir /mnt/e/OpenMK4-work/vespera-shots/cli \
    --scenario arcade --shot-frames 100-1200/10 --log-assets
```

Frames land in `<out-dir>/shots_<scenario>/`, outside the checkout. They are
the game's pictures: keep them out of the repository.

The matching OpenMK4 frames come from the headless engine at the same size:

```sh
openmk4 --data-dir /mnt/e/OpenMK4-work/install --headless --glide \
    --width 640 --height 480 --start-fight --p1 0 --p2 5 --stage 3 \
    --headless-frames 120 --screenshot well_120.png
```

## What the Arcade run loads

From `OMK4_LOG_FOPEN=1` on the Arcade scenario (Kai against Scorpion):

| Frame | Asset |
| --- | --- |
| 0 | `menu.tga`, `anim\animdat4.AP1`, `anim\animdat4.AP0`, `geogfx\mk4font_.geo` |
| 3 | `geogfx\eurocom_.geo` |
| 255 | `geogfx\attract_.geo`, `geogfx\opt_geo.geo`, `geogfx\MKlogo_g.geo` |
| 300 | `geogfx\mode_sel.geo` |
| 361 | `geogfx\well_geo.geo`, `geogfx\select_g.geo` |
| 503 | `geogfx\ladder_g.geo` |
| 825 | `geogfx\shared_g.geo`, `geogfx\share2_g.geo`, `geogfx\me_geo.geo`, `geogfx\sc_geo.geo` |

The first Arcade fight is in `well_geo.geo` (OpenMK4 stage 3, "Well of
Souls"), with the fighters `me_geo.geo` (Kai) and `sc_geo.geo` (Scorpion).
The menus, the fighter select and the tower are drawn from `.geo` scenes
(`mode_sel`, `MKlogo_g`, `opt_geo`, `select_g`, `ladder_g`), not from loose
images.

## Differences found, fight in `well_geo.geo`

Retail frames 860, 950 and 1060 against OpenMK4 frames 30, 120 and 300.
The fighters start at the same simulation positions in both
(`p1_x` −85196, `p2_x` 85196 in 16.16), so the differences are presentation.

1. **Camera.** Retail sits low and close: the fighters stand about half the
   screen tall and a third of the screen apart. OpenMK4 uses a hand-set eye
   and target (`render_fight_scene_3d`, `src/game/omk4_game.c`, eye offset
   +0.55/+1.15, 42° vertical FOV), so the fighters stand about a third of the
   screen tall, much further apart, seen from above. The retail camera is the
   chase camera mk4decomp documents in `src/engine/stage_camera_init.c`
   (FOV words `0xE666`/`0xF333`, 0.8 follow gain, ±0.3 clamp per frame).
2. **Round intro.** Retail flies the camera in from the far end of the arena
   while both health bars fill from red, shows `ROUND 1` in the white
   `mk4font_` lettering and then a large red `FIGHT!`. OpenMK4 starts at the
   fight camera with full bars and a yellow `ROUND 1`.
3. **Stage geometry.** OpenMK4 skips every stage sub-mesh whose centre lies
   within ±160 units of the origin and whose spans are under 360, and every
   non-floor piece nearer the camera than z 1.55 (`render_stage_3d`). Both
   are guesses, and retail shows pieces the filter removes.
4. **Lighting.** Retail's arena is warm and dark, lit by the lava gate; the
   fighters are dark-skinned and strongly shaded. OpenMK4 applies a
   per-stage "mood" table with a greenish ambient, two flickering point
   lights, specular and rim terms (`get_stage_mood`, `render_fight_scene_3d`)
   that are not taken from the game.
5. **Shadows.** Retail draws hard, dark projected shadows under each fighter;
   OpenMK4's are faint.
6. **Arena props.** Retail scatters bloody heads in this arena; OpenMK4 shows
   a rock and a skull.
7. **Fight HUD.** Retail's health bars have a yellow outline and a red
   underlay, the inactive side reads `PUSH START`, and there is no stage
   caption. OpenMK4 has no outline or `PUSH START`, uses its own bevel
   shapes, and prints the stage name at the bottom.
8. **Kai.** Retail Kai wears a dark red vest over the torso; OpenMK4 shows a
   bare torso with a sash. Not yet traced to a cause (sub-mesh selection,
   texture page or lighting).

## Differences found, front end

- **Legal screen.** Retail opens on the white legal text (Midway, GT
  Interactive, Eurocom); OpenMK4 opens on a movie frame with a skip prompt.
- **Main menu.** Retail: the `MKlogo_g` logo, the two gold skulls and six
  stone buttons (`ARCADE`, `TEAM`, `ENDURANCE`, `TOURNAMENT`, `PRACTICE`,
  `EXIT GAME`) with `UP/DOWN TO CHOOSE` and `ACTION KEYS SELECT`. OpenMK4
  draws its own menu (`2P VERSUS`, `ONLINE ROLLBACK`, `OPTIONS`,
  `MOVIE THEATER`) over a purple skull backdrop.
- **Mode and fighter select.** Retail goes through the `1 on 1 / 2 on 2`
  screen, the `SELECT YOUR FIGHTER` portrait grid (`select_g`) and the
  climbing tower of portrait pillars (`ladder_g`). OpenMK4 has one screen of
  its own with a 3D fighter preview.

## Next

Each item above should be replaced with behaviour taken from the game (the
decompilation's notes, or values read live through the hook), then checked
against a retail capture of the same frame.

## The retail fight camera, measured

`OMK4_CAM_OUT` (or `record_original_traces.py --cam-trace`) writes the fight
camera node every logic step: the packed index at `0x00528A90` (mk4decomp's
`g_camRecIdx` `0x0052AB10`; this part of the CD build's `.data` sits `0x2080`
lower), node `+0x54..+0x5C` position and `+0x60..+0x68` rotation, 16.16, in
MK4 axes (x right, y down, z into the screen). Recorded on 17 December 2026:

| Run | What the camera does |
| --- | --- |
| Arcade, `well_geo.geo` | Frame 825: (0, −1.5, −53.77). z gains 0.03/frame² to a cap of 1.0/frame (frames 855–875), then brakes inside −18 to a floor of 0.08/frame: −14.26 (880), −10.82 (885), −8.68 (890), −7.83 (895), −7.43 (900), −7.03 (905), and stops at −6.945. Rotation stays 0. |
| Versus, `elder_ge.geo` | Frame 1275: (−7, −1.5, 0) with yaw π/2. Holds 22 frames, then orbits radius 7 round the centre: yaw 1.33 (1310), 0.61 (1325), 0.16 (1340), 0 by 1356, ending at (0, −1.5, −7). |
| Both fighters walking right, `elder_ge.geo` | The camera keeps yaw 0 and only translates in x. It starts once the midpoint is about 1.6 units off-centre, follows at up to about 0.05/frame, and stops 1.63 behind the midpoint (midpoint 9.083, camera 7.456). Height stays −1.5 and distance about 7.0. |

With fighters at x = ±1.3 the separation rule (mk4decomp
`CameraAimSplineDriver`: clamp(sep × 1.7625, 7.05, 10.5)) never pulls back, so
the camera stays at 7.0 throughout these runs.

OpenMK4 now follows these numbers (`update_fight_camera`, `step_cam_intro`
in `src/game/omk4_sim.c`): level gaze at 1.5, no yaw, a 1.6-unit pan dead zone
at 0.05/frame, the separation pull-back, the Well approach and the Elder Gods
quarter orbit as recorded. The Tower (tomb, prison, forest, snake) and Sky
(wind) intros follow mk4decomp's start points and timings but use smoothstep
paths, because their spline tables (`0x4E3A60`, `0x4E3AE0`, `0x4E3B38`) are
not yet reproduced. The projection is retail's: focal lengths 819.2 × 960 px
at 640×480 (`ProjectVertex`, mk4decomp `src/engine/project_vertex.c`), so a
4:3 frame uses P[0][0] = 2.56 and P[1][1] = 4.0; Enhanced 16:9 keeps the same
camera, vertical framing and proportions and widens the view
(P[0][0] = 2.56 × (4/3) / aspect). Fighters render at 1/256 world unit per
`.GEO` unit, as `RenderSceneNode` does.
