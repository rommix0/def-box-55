# Def Box 55 app icon (short design)

Approved by the user on 2026-11-27.

## Intent

Def Box 55 shows JUCE's default icon. It should have its own, which shows up on the standalone
app (the program file, the taskbar, the title bar and Alt-Tab) and on the `Def Box 55.vst3`
folder in Explorer. FL Studio's plugin browser uses its own pictures, so the icon won't show
there; that is expected.

## Approaches

Mockups were rendered at 256, 48, 32 and 16 px on light and dark backgrounds
(`build/renders/icon_mockups*.png`, `icon_c_*.png`).

- **A, striped "55":** the panel's model number on a dark tile. It was the clearest at 16 px.
- **B, Myrtle on orange:** too detailed below 48 px.
- **C, mini panel (chosen):** a dark tile with the orange rule, two knobs and the red LED. The user
  chose it because it reads as a face: the rule is the brow, the knobs are the eyes and the LED
  is the mouth.

## Design

- **Colours** are the panel's: tile `#26262a` with a `#3a3a40` edge, brow `#e8742a`, knob faces
  near-black with `#3a3a40` rims, pointers `#e23b2b`, LED `#ff3b1f`.
- **`assets/icon.svg`** (detailed, 256 px wide, used for 48 and 256 px):
  - a rounded tile with a thin edge;
  - a thin orange brow across the top third;
  - two knobs with rims as the eyes, with their pointers at different angles (about -50° and -100°);
  - a red LED with a faint ring, centred below them.

  It matches the "C" mockup.
- **`assets/icon_small.svg`** (bold, 32 px wide, used for 16 and 32 px):
  - the tile fills the canvas;
  - the brow is heavier;
  - the eyes are bigger, with no rims;
  - the pointers are thick;
  - the LED is bigger, with no ring.

  It matches the "C small version" mockup.
- **Build:** `ICON_BIG assets/icon.svg` and `ICON_SMALL assets/icon_small.svg` in `juce_add_plugin`.
  JUCE picks the smallest drawing that is at least as wide as each icon size. So the small one
  makes the 16 and 32 px icons and the big one makes 48 and 256 px. On Windows, the build puts
  them in the exe's `.ico` and copies a `Plugin.ico` plus `desktop.ini` into the VST3 bundle.
- **Hand-written SVG**, like the logo and the decal, so it is easy to tweak.

## Out of scope

- A macOS icon: it would come from the same SVGs when there's a Mac build.
- Any change to the panel.

## Left to the builder

- Exact coordinates within the sizes described above.
- How to check the result: the built exe has an icon at 16/32/48/256, the VST3 bundle has
  `Plugin.ico`, and each size is rendered for the user to look at.
