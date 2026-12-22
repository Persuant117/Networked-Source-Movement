# Engineering notes and validation plan

## Source inspection

The snapshot contains nine recovered source and module files (1,033 lines, including comments and blank lines). The original behavior is preserved; text encoding and line endings are normalized for repository readability. No movement feature or networking fix has been added during portfolio preparation.

The following values are defaults in `FSourceMovementConfig` and `USourceMovementComponent`; Blueprint overrides may differ.

| Parameter | Default |
| --- | ---: |
| Wish-speed limit | 600 Unreal units/s |
| Ground acceleration | 8,000 units/s² |
| Air-control multiplier | 0.2 |
| Ground friction | 8 |
| Gravity | 980 units/s² |
| Jump impulse | 420 units/s |
| Maximum attempted step height | 45 units |
| Client send interval | 1/60 s |
| Pawn replication update frequency | 20 Hz (minimum 10 Hz) |
| Saved move capacity | 64 |
| Position tolerance | 6 units |

The send interval is a tick-driven target, not a fixed-rate simulation or guaranteed network packet frequency. Individual pending moves are sent as separate unreliable RPCs. The saved-move buffer is bounded by count, not by elapsed time.

## Known limitations / review findings

These are observations from static source inspection, not runtime bug reports.

| Area | Observation and possible next step |
| --- | --- |
| Component replication | `ServerState` is registered for replication and the pawn replicates, but the component does not explicitly enable its own replication in C++. Verify the Blueprint/component configuration before assuming RPCs or state replication work. |
| Replay inputs | Saved moves contain input axes, jump and delta time, but not historical controller yaw or crouch requests. Replay uses the current controller and crouch state, potentially producing different results. Capture relevant simulation inputs and authoritative stance. |
| Correction threshold | `OnRep_ServerState` checks position tolerance, but `ReapplyPendingMoves` then unconditionally restores authoritative state. The current tolerance does not prevent a reset/replay. Compare predicted state at the acknowledged sequence if implementing tolerance-based correction. |
| Packet loss and reordering | The server rejects all sequence IDs at or below the newest accepted ID. If a newer move is accepted before an older missing move, the older move cannot subsequently be recovered by retransmission. Consider contiguous acknowledgments or an ordered recovery design. |
| Input validation | The server checks that delta time is greater than zero and at most 0.5 s and rejects older sequences; there is no cumulative time budget, explicit finite-value validation or comprehensive abuse resistance. Do not treat this protocol as cheat-resistant. |
| Remote movement | Non-owning clients apply authoritative transforms immediately; interpolation and smoothing are not implemented. The locally controlled authority path also needs explicit state-publication testing. |
| Input release | Movement binds `Triggered` but not `Completed`/`Canceled`. Check whether input axes clear when keys are released with the recovered Enhanced Input setup. |
| Collision and steps | Velocity is projected onto the contact plane, but there is no full remaining-time slide solver. Step-up attempts use the original delta and do not fully roll back every partial move on failure. Verify slopes, tight corners and blocked step attempts. |
| Frame-rate dependence | Per-frame delta times drive simulation and the send accumulator. There is no fixed simulation step or substepping; behavior under varying frame rates and hitches remains unverified. |

Wall jumping is not included in this snapshot. No additional gameplay features are necessary to demonstrate the current architecture.

## Proposed runtime validation

No Unreal Engine compilation or gameplay testing has been performed on the recovered snapshot as part of repository preparation. The tests below are a proposed plan, not results.

| Test | Suggested success criterion |
| --- | --- |
| Clean build | Restored project compiles with Unreal Header Tool and Unreal Build Tool in the matching engine version. |
| Local movement | Walking, stopping, air strafing, jumping and crouch/uncrouch behave as intended; no penetration or sticking in the test scenarios. |
| Dedicated server, two clients | Both players move and receive authoritative updates; remote pawns remain observable and server/client states converge after input stops. |
| Latency | Repeat movement at baseline and approximately 100–150 ms RTT; measure correction frequency and positional error rather than assuming smoothness. |
| Packet loss | Repeat at 1% and 3% simulated loss, logging missing sequences, acknowledgments and convergence. |
| Frame-rate variation | Compare trajectories at 30, 60 and 120 FPS, including a simulated hitch. |
| Prediction edge cases | Change view direction, jump and crouch while moves remain unacknowledged; compare server state with client replay. |

A short recorded two-client test, with measured latency and correction behavior, would be the most useful future addition to the portfolio.
