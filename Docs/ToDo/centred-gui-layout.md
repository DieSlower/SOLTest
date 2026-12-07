<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Centred 16:9 GUI layout (super-wide screens)

A future ticket: lay out every GUI from the centre of the screen so that on super-wide monitors the sides stay empty.

User rule (2026-12-05): "We should scale all GUIs proportionally to vertical resolution. The GUI should be calculated from the center of the screen, so if the screen is longer, like on super wide monitors, the sides just stay empty. But if a box is 10px on a 1080p, it should be 20px on a 2160p."

## Already done (part 56g-2a of ticket #56)

- The flight HUD canvas and the hologram frames use one shared rule: scale = viewport height / 720, no cap and no floor (the HudScale slider was removed).
- UMG menus follow the engine DPI curve (shortest side / 1080), so the HUD and frame scale is 1.5x the UMG DPI scale on any landscape window 480-8640 px high (SDD 8 Amendment 4).
- The hologram cursor is a fixed 18 px.

## Not done (this item)

- The #61 key icon and key card are hard-coded at x = `HUD_MARGIN_PX` x UI scale from the screen's left edge (`SOLKeyMenu::IconRect` and `SOLKeyMenu::CardContentOrigin` in `UI/SOLKeyMenu.cpp`), not at the date card's left: both must be changed to the layout rect's left when the centred layout is built (their tests in `Tests/KeyMenuTest.cpp` pin the x).
- Anchor every GUI to a centred 16:9 layout rect: width = min(screen width, height x 16/9), offset = (screen width - that width) / 2. On 21:9 and 32:9 screens the HUD (left block, radar, cards, target-zoom panel, lane labels), the hologram frames, the UMG menus, the jump map and the overlays stay inside the centred area with empty sides.
- Open question: what happens on screens narrower than 16:9 (4:3, 16:10)? Letterbox the layout rect, or let the layout use the full width?
- Strokes and the glow pad do not scale yet: lines are a fixed `HUD_LINE_HALF_WIDTH_PX` 0.5 (1 px), the glow quad pad a fixed `HUD_GLOW_PAD_PX` 32 px, and the text shadow offset grows only above scale 1. A 3x layout at 4K therefore has 1 px lines, against the rule above (10 px at 1080p is 20 px at 2160p). Scale them with the layout (a look and GPU fill change, the user's call; `Docs/TECH_DEBT.md`).
- Testing: the supported minimum is 1280x720 and tests run at 1280/1920/2560 wide. A windowed game is clamped to the desktop's work area for smokes that do not lift the window size limit. The profile smokes (`UI/SOLHoloMenuProfileSmoke.cpp`, `Menu/SOLSolidMenuProfileSmoke.cpp`), the NPC and thruster smokes and, since 56g-2a, the target-zoom HUD smoke lift it (`SWindow::SetSizeLimits`, then `r.SetRes <w>x<h>w`), and the hologram menu profile ran at 3840x2160 and 3840x3744 that way. Super-wide smokes (for example 3440x1440 and 5120x1440) need the same lift in whichever smoke checks the centred layout.

## Scope and process

Touches roughly 130 `mUiScale` uses and every edge anchor (`Canvas->ClipX`) in `Source/SOLTest/UI/SOLFlightHud.cpp`, `SOLHoloFrame.cpp` and the menus. The target-zoom panel layout (above the radar, right-aligned: part 56g-2b) will have to move with it. When picked up it needs a `grill-me`, an SDD and a plan.
