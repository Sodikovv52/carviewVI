# carviewVI

[По-русски](README.ru.md)

Opens a built GTA VI car, shows it from every side and looks for mistakes in it, without starting the game.
One small `.exe` for Windows 10 and 11. No installer, browser, server, Python or cache folder.

![The report beside the car](docs/window.png)
![Lights and moving parts](docs/lights.png)

## Start

1. Download `carviewVI-windows-x64.zip` from Releases and unpack it anywhere.
2. Run `carviewVI.exe` and drop the folder with your car's `.zft` files on the window.

The program only reads the build. It never changes models, archives or game files.
It writes `carviewVI.json` (your settings) next to itself, and a report, picture or camera file only when you ask.

## What it finds

| Group | Examples |
|---|---|
| Crash | broken file, missing level, a triangle pointing at a missing vertex, a wrong light points checksum |
| Glass | more glass than stock (it breaks as one film), wrong drawing order, glass on wrong bones |
| Floating or sunk | lettering and roof mounts that hang in the air or sink into the body |
| Lights | a lamp with no light point near it, points outside the glass, siren modules over the plate |
| Mounting | window glass that will lag behind its frame, pieces left on the body when a door opens |
| Paint | black plastic that will be painted with a door, a stretched livery |
| Impact | cage nodes that will jump after a hit |

A clean report does not promise that the game will accept the car. Every report ends with a short list of things to look at in the game.

## Window

- Left mouse button turns, right button or Shift moves, the wheel zooms, a click names the part, bone, material and panel.
- Keys: `1`-`9` views, `Space` switches the two compared builds, `Ctrl+O` opens a folder, `F5` reloads.
- Click a line of the report to fly to the place.
- The build is loaded again by itself when its files change.
- *Photo* puts a game screenshot over the car or beside it and keeps the camera next to the picture.
- *Changes* lists what differs between two builds.

## Stock files

Some checks compare the car with the stock one. Put the stock files of the car here:

```
stock\<car>\<car>.zft, <car>_hi.zft, <car>_mid.zft, its parts and the .zmt with light points
```

Take them from your own copy of the game with [vicerpf](https://github.com/0x000NULL/vicerpf), in the form that `cat --loose` writes.
Without them the program still works and says which checks were skipped. No game files are included here.

## Command line

```
carviewVI-cli check <folder> [--json report.json]
carviewVI-cli diff  <folder1> <folder2>
carviewVI-cli shot  <folder> --out car.png --view 9 --lights head,tail --open boot
```

Exit code: 0 no errors, 1 errors found, 2 wrong command or folder. Run it without arguments for all options.

## Settings

`carviewVI.json` next to the program, all lines are optional:

| Name | Meaning |
|---|---|
| `stock` | folder with stock files |
| `shots` | folder with your screenshots |
| `livery` | folder with livery pictures, `<number>.png` |
| `language` | `ru` or `en` |
| `scale` | size of the interface, for example `1.25` |

Any car opens as it is. Names of versions, colours and part sets come from a profile: see [docs/PROFILE.md](docs/PROFILE.md).
The program has a profile of the Police Buffalo (`buffalo6`).

## What is guessed

Colours of plastic, opening angles, the flash rate, wheel outlines and the distance of the far model are assumed: the model files do not hold them.
Pink checkers mean that the picture is not in the build, usually because the game supplies it.
Checks were tuned on many builds of one car (`buffalo6`). On other cars only reading and false alarms were tested, so please report mistakes.

## Build

Visual Studio 2022 or its Build Tools with C++ and the Windows SDK, then:

```
build.bat
```

There are no other dependencies.

## Thanks

The model reader is written from the format description of [vicerpf](https://github.com/0x000NULL/vicerpf) (MIT, © 2026 Ethan Aldrich).

## License

© 2026 ya_soda. You may use carviewVI for free and change the code for yourself, and pull requests are welcome.
Without the author's consent you may not publish copies, changed or not, or make money from the program. What you make with it is yours.
Full text: [LICENSE](LICENSE).

This is a fan project, not connected with Rockstar Games or Take-Two Interactive.
