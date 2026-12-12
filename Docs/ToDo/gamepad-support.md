<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Gamepad flight and UI navigation

Deferred in the #24 Limit Theory decision pass (2026-12-09, catalogue row 24, F-248, size M-L, "Absent" in SOLTest). No reason is recorded for the deferral, the owner deferred it. It has no ticket yet.

**What Limit Theory did.** LT's bindings are combinators (`Key`, `Pair`, `Or`, `And`, `MouseX`, `GamepadAxis`, with `:delta()`, `:invert()` and `:setDeadzone()`), which keep the device apart from the intent (`ShipBindings.lua`, `WIP/Control.lua`, `WIP/Gamepads.lua`). Its gamepad map: left stick thrust and strafe, right stick yaw and pitch (pitch inverted), LB and RB roll, LT analogue boost, RT fire, X lock target, B clear target, Y dock. Its UI had a navigation group (`UI/NavGroup.lua`) for moving focus between widgets, and gamepad glyphs.

**What SOLTest has today.** Keyboard and mouse only. Flight uses the keyboard plus the mouse virtual joystick. Rebinding is custom, not Enhanced Input user settings: `SOLKeyBindings` defines the rebindable ship actions (stable ids, labels, default keys), the overrides (id to key name, only those that differ) are stored in `USOLSettingsSave::KeyOverrides`, and the pawn builds its mapping contexts in C++ (SDD 8). SDD 8 treats gamepad keys as ordinary keys with no special handling. The menus (the hologram in-flight menus and the solid menus) take mouse and keyboard plus the hologram cursor and hover glow. A keyboard and gamepad navigation redesign was deliberately left as a future idea in SDD 42 (D5), SDD 46 (D6) and the grill notes for #42 and #46. SDD 33 lists gamepad glyphs and a gamepad layout as out of scope for the player documentation.

**What it would take.**

- An analogue flight scheme beside the mouse virtual joystick: stick axes into thrust, strafe, yaw, pitch and roll, with deadzones, response curves and the pitch invert option, and boost on an analogue trigger.
- Gamepad keys in the custom binding layer (`SOLKeyBindings`, `SOLKeyCaps`, `SOLKeyDiagram`, the Settings key page), including conflict handling against the existing keyboard bindings.
- Menu focus and navigation for the hologram and solid menus (focus ring, directional movement, confirm and back), without breaking the hologram cursor. This touches the same layout code as `centred-gui-layout.md`.
- On-screen glyphs for the active device in the key menu, the Help glossary and the HUD prompts.
- Text and docs: the key menu and Help text, `Docs/PLAYER_GUIDE.md` and `Docs/GAME_MECHANICS.md` must describe the gamepad controls (the in-game info screen must stay truthful).
- Persistence: a change to the binding layout or the `USOLSettingsSave` key overrides is a persisted-schema change. It needs versioning and migration (never silently discard a player's bindings) and the owner's approval before the version is bumped.
- Tests for the axis mapping and the new binding ids, plus a PIE smoke check.

Nothing in the docs ties gamepad support to VR or couch play, and VR work is deferred until after procedural terrain, so it is not treated as a VR item here.

Grill this properly when picked up: it touches input, the persisted key layout (a schema decision) and both menu systems.
