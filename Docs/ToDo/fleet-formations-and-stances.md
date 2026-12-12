<!-- SOLTest / Copyright © 2026 Acid Rain Studios LLC -->

# Fleet formation and stance selection

Deferred in the #24 Limit Theory decision pass (2026-12-09, catalogue row 93, F-228, size M, "Absent" in SOLTest). No reason is recorded for the deferral, the owner deferred it. It has no ticket yet.

**What Limit Theory had.** The Details window of the command panel (`CommandControl:buildDetailsPanel`) listed Formation buttons (Standard, Wedge) and Stance buttons (Passive, Aggressive, Defensive), but they were not wired to anything. LT's real formation behaviour was the `Escort(target, offset)` action, which flies to the target's position plus an offset in the leader's frame (plus the target velocity over one second), aligned to the leader's forward and up. SimResearch F-228 also describes a formation editor idea.

**What SOLTest plans.** The AI side of formations is already ticketed:

- #100 Escort formations (row 68): NPC and owned-ship escort with slots in the leader's frame. It needs an owned fleet, #91 and #116.
- #116 Command (RTS) panel: select, groups and orders (row 92), extending the jump map pick gesture (#20). It needs #40, the owned fleets (#94, #100) and #91.
- #91 Action and task stack per entity (row 54), the substrate the orders run on.

SDD 20 (hologram map and move orders) puts formation and fleet orders out of scope. The roadmap review of December 2026 groups #100 and #116 into one grill together with this row.

**What this note adds.** The player-facing side that LT never finished:

- Selecting a formation (a Standard line or cluster, a Wedge, and later authored ones, with the formation editor idea from F-228) for a selected group in the command panel.
- Selecting a stance (Passive, Aggressive, Defensive) per ship or group, and what each means for the AI: whether it opens fire unprovoked, returns fire only, holds position, or breaks formation to engage and then returns. These meanings are open design questions.
- Where the choice is stored on the entity (the task stack, #91) and whether it is saved with the owned fleet.
- UI: the buttons or menu entries, their state display, the Help glossary and the in-game info screen.

**Blocked on** #91, #116 and #100: there is nothing to select a formation for until the owned fleet, the command layer and the escort behaviour exist. Size M. Any persisted fleet data it adds is a schema decision that needs the owner's approval.

Grill this properly when picked up, ideally in the same grill as #100 and #116: it touches the AI task model, the command UI and possibly saved fleet data.
