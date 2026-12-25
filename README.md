# Keystone

A Gothic cathedral of 227,847 stones that really stands, until you take away its buttresses.

![Coloured light from the rose window](docs/rose.jpg)

A Gothic cathedral, laid stone by stone in code. A native Mac app, two films and a web page show the same building.

- **Stone.** 227,847 stones in building order, 123 painted windows, 68 million triangles. No model, picture, sound or piece of music comes from outside.
- **Light.** Path-traced sun, sky and candles. The glass colours the light, and dusty air shows the beams.
- **Weight.** About 182,000 blocks touch in 690,862 beds. A solver finds the forces that carry 83,982 t to the ground.
- **Fall.** Without their flying buttresses, three bays collapse: 22,795 rigid blocks with friction, cracks and impacts.
- **Sound.** The echo is traced through the same triangles as the light. Organ, choir and score are synthesised.

![The forces in the stone](docs/weight.jpg)

## Open it

There is no download yet. Build it once from source; the forces, the fall and the music are calculated on your Mac:

```
./build.sh && ./data.sh && ./build.sh
open build/Keystone.app
```

It needs macOS 26 and an Apple GPU with hardware ray tracing (M3 or later). It takes 11 to 15 GB of memory and 370 MB of disk. It was made and measured on an M5 Max only.

| Part | What it does |
| --- | --- |
| Film | Plays both films live, from any scene. |
| Build | Runs the building work, or stops it at any stone. |
| Light | Sets hour, day, clouds, mist, snow and candles. |
| Weight | Shows the forces, cuts a slice, takes the flying buttresses away. |
| Sound | Organ with twelve stops, played with the mouse or with the letter keys. |

Walk with W A S D and look around with the mouse. Click a stone to read its weight and its load. The button `?` lists all keys.

## Make it

| Command | Result | Time on an M5 Max |
| --- | --- | --- |
| `./build.sh` | Tools, shaders and app in `build/`. Only changed files are compiled again. | 6 seconds |
| `./data.sh` | Forces, fall, music, knocks and icon in `build/data/`. Run `./build.sh` before it and after it. | 13 minutes |
| `./check.sh` | 53 checks against known answers. | 30 seconds |
| `python3 test/app.py` | 40 checks in the running app, which it uses as a visitor would, without sound. | 3 minutes |
| `./film.sh cathedral`, `./film.sh fall` | The films in 4K, 60 pictures a second, in `film/`. | 25 and 7 minutes |
| `./web/make.sh` | The web page in `build/page/`. It needs both films, and opens the app for a minute, without sound, to photograph it. | 10 minutes |

You need Xcode with the Metal toolchain, `ffmpeg` and Python 3. `out/` is only for trials and can be deleted at any time.

## Where things are

| Folder | Contents |
| --- | --- |
| `src/core` | The building: plan and measures, stone cutting, windows, fittings, town, order and dates of the work |
| `src/physics` | `statics` finds the balance, `flow` turns it into curves, `collapse` moves the blocks, `record` stores the fall |
| `src/render` | Metal: path tracing, light cache, noise filter, sky, dust, force lines, visible sound, echo tracing |
| `src/audio` | Organ pipes, singers, score, rooms |
| `src/app` | The app (`live`, `panel`), the films (`film`), the live sound (`sound`), the tool (`cli`), the checks (`check`, `known`), the measurements of the picture (`lab`) |
| `web` | The page and the script that makes its films, pictures and sounds |
| `test` | The test of the running app |

`build/keystone` is the tool behind all scripts. For example, this makes one picture:

```
./build/keystone --o out/a.png --w 1920 --h 1080 --eye -50,1.7,1.6 --at -20,9,-.6 --fov 74 --hour 11.6 --day 140 --spp 64
```

## How it was checked

- Statics: towers, brick walls, a block on a slope, and round arches just above and below the thickness of 10.7 % that theory demands.
- Echo: a closed stone room gives 10.54 s, and Eyring's formula gives 10.54 s.
- Sun: its height at noon in June, in December and at the equinox, at 49.4° north.
- Fall: no block is lost, none sinks into the ground (3 cm at most), and the total height of the blocks never grows. The solver gives the same result every time, to the last bit, with 1, 7 or 10 threads. Rays meet the moving stones where the recording says they are.
- Picture: `./build/keystone --truth DIR` compares single pictures of the app with slow, exact ones. `--cuts DIR` does the same for the first second after each cut of the film. `--pace 1.5,2.2` gives the milliseconds of each step at these inner sizes.

## What is simplified

- 1.9 % of the beds could not hold with stone alone. They have iron cramps, as many old churches do.
- 0.003 % of the weight does not find a way to the ground.
- Only three bays can fall, and the fall is a recording of the solver: 15 seconds took 9 minutes to calculate.
- Small chips, breaking glass and falling candle crowns follow simple rules. The look of the dust is set by eye.
- The pulses on the force lines are decoration. The lines are not.
- Visible sound runs 18 times slower than real sound.
- Far places and the street are louder than they would be. Closed windows do not hold sound back.
- Stored light is scaled, not calculated again, in the first moments after the hour changes.
- The app shows about 65 pictures a second, and about 60 during the fall. To hold this pace it traces fewer points in heavy views, so moving stones look a little coarser there. In its title scene, flying blocks have no bevels and carved stones vanish early; the 4K film shows all of them. When a heavy view begins, the pace can drop to about 45 for a second.
- Each point gets only a few light rays, and a filter removes the noise. While stones fly, small points of light still twinkle on fine carvings. In the time lapse, a patch of sunlight that runs over the stone leaves a short trail.

Built with [Claude Code](https://claude.com/claude-code). [MIT licence](LICENSE).
