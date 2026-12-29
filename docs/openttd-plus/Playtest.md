# OpenTTD++ playtest

## PT-001 · Show OpenTTD++ in the game version

The version shown at startup begins with `OpenTTD 2026…`. Use `OpenTTD++` as the game name and keep the generated build identifier.

- [ ] Start the game and verify that the version reads `OpenTTD++` followed by the current build identifier.

## PT-002 · Add both plus signs to the start screen logo

The start screen logo reads `OPEN TTD`. Add two plus signs after the final `D` in the same style as the lettering.

- [ ] Start the game and verify that the logo reads `OPEN TTD++` with both plus signs fully visible.

## PT-003 · Fit the Rail Design window on the screen

The Rail Design window extends beyond the edge of the screen when it opens. The player cannot resize it to fit. Use the available game area and the current interface scale to set the initial window size. Keep the resize handle within reach.

- [ ] Press `Shift+D` at the affected resolution and interface scale. Verify that the whole window fits inside the game area when it opens.
- [ ] Make the window smaller and verify that the player can still reach all controls, including **Build**.

## PT-004 · Open Rail Design from the railway construction toolbar

The player has to know the `Shift+D` shortcut to open Rail Design directly. Add a visible **Rail Design** button to the railway construction toolbar. Keep the keyboard shortcut.

- [ ] Open the railway construction toolbar and click **Rail Design** using only the mouse. Verify that the editor opens.
- [ ] Close the editor and press `Shift+D`. Verify that the same editor opens.

## PT-005 · Make the curve selector easy to find

The player opened Rail Design but could not find how to create a curve. The shape button shows only the current shape, initially **Straight**. Make it clear that this button also selects curves.

- [ ] Start a new design. Verify that a first-time player can find the shape selector, select a 45° or 90° curve and see the preview before construction.
