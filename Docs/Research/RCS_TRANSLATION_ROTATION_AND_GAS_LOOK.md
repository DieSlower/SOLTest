<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# RCS: one thruster set for translation and rotation, and how a gas puff should look

Snapshot: written for ticket #55 and last changed 2026-11-30; statements about SOLTest's state are a point-in-time view, the built design is in SDD 55.

Research for ticket #55 (thruster gas bursts). Web search was thin on primary sources (see section 4), so claims are marked
**[sourced]** or **[general knowledge]**. Conventions: X nose, Y right, Z top; "gas dir" is the exhaust direction, the force
on the ship is the opposite.

## 1. How one thruster set serves both translation and rotation

A thruster at position `p` (from the centre of mass) with force direction `f = -gasDir` gives force `f` and torque `p x f`.
Every RCS design follows from that one line.

- **Apollo LM [sourced]:** 16 thrusters in 4 clusters (quads) on the ascent stage. In each cluster two jets face opposite
  directions along X, the other two sit 90 degrees apart in the plane normal to X; the two redundant systems are interleaved so
  both can do attitude and translation. The guidance computer chose thrusters and burn times. The crew could pick 2 or 4 X-axis
  jets for X translation ([Apollo RCS history](https://enginehistory.org/Rockets/RPE09.45/RPE09.45.shtml)).
- **Space Shuttle [sourced]:** 44 jets (38 primary, 6 vernier). A digital-autopilot "jet select" module turns a 6-axis
  command into jets, with a phase-plane deadzone to stop chatter and fault inputs per jet
  ([RCS training manual](https://ibiblio.org/apollo/Shuttle/TD0340%20-%20RCS%202102A%20-%20Reaction%20Control%20System%20Training%20Manual.pdf),
  [CSDL-R-881](https://ibiblio.org/apollo/Shuttle/CSDL-R-881%20-%20On-orbit%20Flight%20Control%20Algorithm%20Description.pdf),
  [model summary](https://coco-team.github.io/spaceshuttle/space_shuttle.html)).
- **Dragon, Soyuz, Zvezda [general knowledge]:** same idea, 12 to 28 jets in clusters at the nose and tail, each jet firing for
  both jobs. Pure translation fires jets whose force points through the centre of mass (or a balanced set whose torques
  cancel). Rotation fires an offset pair whose forces are opposite (a couple), so the net force is zero.

### Firing rules [general knowledge, standard practice]

- Pure translation: all jets whose force has a component along the command fire together, evenly; their torques cancel.
- Pure rotation: a **couple**, two jets with opposite forces at opposite offsets (fore jet one way, aft jet the other).
- Mixed command: per-jet demands add, then each jet clamps to its limit.
- Minimum impulse bit (MIB): a jet cannot fire shorter than its valve allows (Shuttle primary about 80 ms), so small demands
  become pulse trains (pulse-width or pulse-frequency modulation) or are dropped inside the deadzone.
- Redundancy: a failed jet is excluded and the rest re-solve.

### Layout that maps onto SOLTest ports (10 jets; add 2 quads for 16)

Current table (SDD 55 4.2): a bow pair (gas +X) and 4 side ports, no stern ports. **Finding:** one side port per direction
cannot rotate the ship. A port on the axis has `p x f = 0` for its own axis, so pitch and yaw need the side ports **split fore
and aft** (an offset couple), and roll needs ports firing tangentially at a radius (the Apollo quad 45-degree placement).
So a rotation-capable table needs 2 more side ports per direction than #55's Q31 table has (4 fore + 4 aft). Q11 (no attitude
puffs in #55) is consistent with this: rotation puffs need new ports, not just new logic.

| Jet (gas dir) | -X | +Y | -Y | +Z | -Z | +pitch | -pitch | +yaw | -yaw |
|---|---|---|---|---|---|---|---|---|---|
| Bow x2 (+X) | 1 | | | | | | | | |
| Fore-L (-Y) | | 1 | | | | | | 1 | |
| Aft-L (-Y) | | 1 | | | | | | | 1 |
| Fore-R (+Y) | | | 1 | | | | | | 1 |
| Aft-R (+Y) | | | 1 | | | | | 1 | |
| Fore-D (-Z) | | | | 1 | | 1 | | | |
| Aft-D (-Z) | | | | 1 | | | 1 | | |
| Fore-U (+Z) | | | | | 1 | | 1 | | |
| Aft-U (+Z) | | | | | 1 | 1 | | | |

Columns are force commands on the ship; 1 = this jet fires for it. Strafe right (+Y) = both Left jets (gas -Y);
+yaw (nose right) = Fore-L plus Aft-R; +pitch (nose up) = Fore-D plus Aft-U; +Z = both D jets; reverse (-X) = bow pair;
+X is the main engine (no RCS). Roll needs 4 extra tangential jets at the hull radius (gas +-Y at top and bottom, +-Z at
the sides), fired as opposite pairs; the formula below drives them too.

### Mixing formula (GPU friendly)

Per jet `i` with force dir `f_i = -gasDir_i` and torque arm `r_i = (p_i x f_i) / R` (R = reference lever, e.g. hull
half-length, so `r_i` is about 1):

```
u_i = clamp( max(0, dot(f_i, T)) + max(0, dot(r_i, W)) , 0, 1 )
```

`T` = translation command in G divided by the per-jet reference G, `W` = rotation command normalised by the same
authority. Pure translation: the torques of opposing jets cancel by geometry because the jets that fire share the same `f`.
Mixed commands add per jet. Then optionally gate with a minimum: `u_i = (u_i < MIB) ? 0 : max(u_i, MIB)`, and for a pulsed
look `u_i *= step(phase_i, u_i)` with `phase_i` a per-jet hash cycling at 10 to 20 Hz. This is a 10 to 16 iteration
dot-product loop, trivial in a vertex shader. Caveat: a plain `max(0, dot)` also fires jets partly aligned with the command
(oblique ones); with axis-aligned ports that is exact.

## 2. Realism of the look

| Type | In vacuum | Notes |
|---|---|---|
| Hypergolic MMH/NTO (Shuttle, Apollo, Dragon Draco) | Nearly invisible plume, faint pale or bluish glow, brief flash at start and end of a pulse; visible as bright **ice or droplet streaks** when sunlit or lit by the ship | [general knowledge]; Shuttle "flashes" were attributed to ice particles in reflected sunlight, not flame ([secondary source](https://thelivingmoon.com/41pegasus/02documents/RCS.htm), weak). |
| Cold gas (N2: Saturn S-IVB TACS, MMU, small sats) | White expanding gas, no glow; visible only where lit; condensation helps | Saturn S-IVB used 6 x 225 N N2 jets ([NTRS](https://ntrs.nasa.gov/api/citations/19730002016/downloads/19730002016.pdf), described in the search summary only). |
| Monoprop hydrazine | Pale, faint, similar to hypergolic | [general knowledge] |

I found **no primary source that quantifies plume brightness**; the visibility comparison is general knowledge.
Plume-physics references (not visibility): [TFAWS 2025 plume modelling](https://tfaws.nasa.gov/wp-content/uploads/TFAWS2025-INTER-II-01_Char-Spcft-Thrst-Plume_Terracciano.pdf).

### Recommendation for the game ship

- **Use cold-gas look**: a white-grey expanding gas puff, **no glow, no flame, no additive blend**. It matches the user's
  rule (ports do not glow, only gas), reads as "RCS" and never competes with the orange main flame.
- Colour: grey-white (about 0.85 to 0.95 albedo, slight cool tint), lit by scene light (or a mild lit-unlit mix so it never
  goes fully black on the night side); this is what the existing translucent grey-white material (opacity 0.25 max) already does.
- Lifetime: a puff is one valve pulse, **0.15 to 0.4 s** with a fast in, slow out (peak at about 15 percent of life, matching
  the existing 2/15 peak). Pulse trains at 8 to 12 Hz read as "chattering jets"; the current 9 Hz flicker fits.
- Expansion: a cone from the nozzle, radius growing from about 0.1 to 0.4 burst lengths, with noise dissolve at the edge and a
  slight length stretch with strength. Opacity scales with strength, never above about 0.25.
- Ports: bare nozzle only (a dark recess), no emissive. Optional **1-frame white flash at pulse start** (hypergolic cue) at
  low weight if the puff alone feels weak; keep it out of the default look.

### Reading at distance (pixel rule, 1080p reference)

| Burst length on screen | Look |
|---|---|
| under 0.5 px | nothing (shader alpha 0, CPU float 0) |
| 0.5 to 1 px | fades in as a faint pale smear of the hull's colour, no structure |
| 1 to 4 px | a short soft translucent streak, direction readable |
| 4 to 20 px | a cone with visible taper and noise |
| over 20 px (chase camera, about 50 px) | full puff: cone, noise dissolve, flicker |

The fades are in pixels, scaled by the graphics-quality factor (SDD 55 Q4). At a chase distance the player's 3.3 m puff is
tens of pixels, so it never reaches a fade edge.

## 3. What this means for #55

1. The six existing ports can show **translation** puffs only; this matches the SDD (Q11 defers rotation).
2. Rotation puffs later need fore/aft side ports (couples) and tangential roll ports; the mixing formula above then drives them
   with no new concepts.
3. Keep the grey translucent gas look, no glow at the ports; optionally a hypergolic-style flash later.

## 4. Source quality

Found: Apollo LM quad description and Shuttle DAP/jet-select documents (above). Not found: primary visual references for
Apollo or Dragon RCS plumes or MMU puffs. If photographic reference is needed, check Apollo and ISS flight footage and NASA
plume-glow papers manually.
