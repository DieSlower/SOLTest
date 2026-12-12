<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# ToDo — Future Planned Items

A lightweight backlog of ideas and follow-up work that's been identified but not yet
scheduled as a ticket/branch. Unlike [`Docs/SDDs/`](../SDDs/) and
[`Docs/Plans/`](../Plans/) (design docs and plans for work that already has an issue
number), these are pre-ticket: the "we should do this eventually" list.

Not the same thing as the known tech debt list in
[`../TECH_DEBT.md`](../TECH_DEBT.md) (tech debt lives there, not in ToDo) — that list is imperfections in code that already
exists (a shortcut taken, a cleanup deferred). This folder is for **new capabilities or
follow-up features** that haven't been built yet.

## Naming

`<short-content-slug>.md` — no issue number, since these are pre-ticket. Example:
`surface-landing.md`.

## Lifecycle

When an item here is picked up, it graduates into a normal ticket: create the issue and
branch, write the SDD under `Docs/SDDs/<issue-number>-<slug>.md` (the ToDo file's content is
a good starting point, not a substitute — run `grill-me` as usual), and once the SDD
exists, delete the ToDo file rather than letting the same idea live in two places.

An item can also close without being built, if the problem it was tracking stops
existing. Delete the file either way — the reasoning stays discoverable in whichever
SDD's *Revision history* prompted the closure; this folder is a live backlog, not an
archive.

## Items

- [`planetary-perturbations.md`](planetary-perturbations.md) — optional gravitational
  perturbations or N-body integration for bodies, beyond pure Keplerian orbits (graduated to #129).
- [`surface-landing.md`](surface-landing.md) — manual and auto (from-orbit) ship
  landing, building on Part 3's surface-lock.
- [`accurate-pole-directions.md`](accurate-pole-directions.md) — real per-body axial
  pole directions and precession, deferred from Part 3.5's simplified fixed-plane tilt (graduated to #128).
- [`star-diffraction-spikes.md`](star-diffraction-spikes.md) — the camera-lens
  cross/starburst flare on bright stars, deferred from Part 4's star field (graduated to #127).
- [`asteroid-ring-collision.md`](asteroid-ring-collision.md) — real collision against
  asteroid-belt and ring-particle bodies, deferred from Part 5 (graduated to #62).
- [`ship-tech-upgrades.md`](ship-tech-upgrades.md) — upgradeable pilot G tolerance and
  ship thrust (equipment), deferred from issue #18.
- [`damage-and-death.md`](damage-and-death.md) — hull damage, pilot injury and death
  (prolonged G drain, impacts), deferred from issue #18 (graduated to #63).
- [`vr-performance-gate.md`](vr-performance-gate.md) — perf smoke at the VR-equivalent
  resolution to keep VR-capable frame rates without a headset.
- [`map-overlays-shape-renderer.md`](map-overlays-shape-renderer.md) — the map's route, waypoint, pick and grid
  overlays on the HUD glow-shape renderer, so the Help glossary can draw them (issue #33, D39).
- [`centred-gui-layout.md`](centred-gui-layout.md) — anchor every GUI to a centred 16:9 layout area so super-wide
  screens keep empty sides (the proportional-to-height scale itself was done in #56 part 56g-2a).
- [`adaptive-body-tessellation.md`](adaptive-body-tessellation.md) — finer Sun and planet meshes as the player gets
  close, so the silhouette stays round (graduated to #130).
- [`cockpit-3d-screens.md`](cockpit-3d-screens.md) — the flight HUD on 3D hologram screens inside the cockpit when the
  camera is zoomed in on the ship (widened into #60).
- [`minor-body-targeting.md`](minor-body-targeting.md) — target asteroid-belt and ring-rock bodies, with their orbit
  line (graduated to #123).
- [`predicted-path.md`](predicted-path.md) — a line predicting the ship's path under the bodies' gravity (needs a new
  key, P now toggles the route overlay).
- [`sun-glow-and-flare.md`](sun-glow-and-flare.md) — a larger Sun glow and lens flare so the Sun reads as the dominant
  light (graduated to #124).
- [`gamepad-support.md`](gamepad-support.md) — gamepad flight and menu navigation, with key rebinding and glyphs
  (deferred in #24, row 24).
- [`fleet-formations-and-stances.md`](fleet-formations-and-stances.md) — player-facing formation and stance
  selection for owned fleets (deferred in #24, row 93, blocked on #91, #116 and #100).
