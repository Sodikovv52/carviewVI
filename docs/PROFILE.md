# Profile of a car

`profiles\<car>.json` next to `carviewVI.exe`. It replaces lines of the built-in [default.json](../profiles/default.json); a full example is [buffalo6.json](../profiles/buffalo6.json).
Every title can be one string or `{"ru": "...", "en": "..."}`.

| Key | Meaning |
|---|---|
| `title` | name of the car |
| `variants` | versions in the list: `parts` (file names without `.zft`, `"*"` for all), `manual` (added by hand, shown as not verified), `chance` (`[part, percent]`), `paint` (linear colour), `tint` (0-1), `livery` (`mask` is the picture number, `layers`, `a`, `b` colours), `unverified` (notes shown on the picture) |
| `attach` | bone for a part: `{"mycar_spoiler": "boot"}`. Without it the bone is guessed from the name |
| `lights` | lamps: `bones`, `color`, `blink`, `needs`, `note`; `alternate` holds two bone lists that flash in turn |
| `movers` | doors and other moving parts: `bones`, `axis` with `min`/`max` degrees, or `move` in metres |
| `cams` | views: `"x,y,z,tx,ty,tz"` and `fov` |
| `panels`, `paint_panels`, `tones` | names of paint panels, which of them take the body paint, colours of the others |
| `distance` | metres where the near, mid and far models change |
| `siren_module`, `plate` | siren boxes and the place of the number plate |

Example:

```json
{
 "title": "My car",
 "variants": {
  "red": {"title": "Red", "parts": ["mycar_spoiler"], "paint": [0.5, 0.02, 0.02], "tint": 0.4}
 }
}
```
