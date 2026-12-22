# Networked Source Movement

A Source-inspired first-person movement prototype in C++ for Unreal Engine 5.7, exploring custom movement simulation, collision handling, client-side prediction and server reconciliation.

The project extends `UMovementComponent` on a custom `APawn` instead of relying on `UCharacterMovementComponent`'s built-in prediction system. Unreal provides collision queries, networking primitives and replication; the movement equations, saved-move handling and reconciliation logic are implemented in the project module.

**Status:** Recovered development snapshot, published as a source-code portfolio. The current archive has not been rebuilt or runtime-qualified. The original project descriptor, configuration and binary assets are not included.

## Engineering highlights

- **Movement simulation:** controller-relative wish direction, projection-based ground and air acceleration, horizontal friction, gravity and jumping.
- **Collision handling:** swept capsule movement, velocity projection against contact normals, obstacle step-up attempts and walkable-floor detection.
- **Crouching:** adjustable capsule height with an overhead-clearance sweep before returning to standing height.
- **Client prediction:** local simulation before receiving server updates, sequence-numbered saved inputs and a bounded pending-move buffer.
- **Server reconciliation:** unreliable movement RPCs, retransmission of pending inputs, duplicate/old move rejection, replicated authoritative state and replay of unacknowledged moves.
- **Input integration:** Enhanced Input action bindings for movement, look, jump and crouch.

## Architecture

```mermaid
flowchart LR
    I[Enhanced Input] --> P[Player pawn]
    P --> C[Local movement simulation]
    C --> W[Predicted capsule position]
    C --> Q[Saved move buffer]
    Q -->|Unreliable RPCs| S[Server movement simulation]
    S --> A[Authoritative state and sequence ACK]
    A -->|Replication| R[Client reconciliation]
    R -->|Reset and replay pending moves| C
    A -->|Replication| O[Remote pawn state]
```

The client and server call the same `SimulateMove_Internal` routine. Clients immediately simulate local input, then send pending moves to the server. The server re-simulates accepted inputs and publishes location, velocity, grounded state and the last processed sequence ID. The owning client removes acknowledged moves and replays remaining inputs from that state. This is the implemented design; its reliability under real network conditions has not been reverified for this snapshot.

## Movement mathematics

Movement input is transformed using the controller's yaw into a normalized horizontal **wish direction** `d`. With current velocity `v`, wish speed `s` and time step `dt`, the acceleration routine computes:

```text
projected_speed = dot(v, d)
remaining_speed = s - projected_speed

if remaining_speed > 0:
    delta_speed = min(remaining_speed, acceleration * dt)
    v = v + delta_speed * d
```

Air acceleration uses a reduced acceleration coefficient. The directional limit constrains the component of velocity along the requested direction rather than the magnitude of the entire velocity vector. This is the basis for Source-style air strafing. Ground friction reduces horizontal speed proportionally to the current speed and elapsed time.

Collision response projects velocity onto the contact plane, using the equivalent of `v - dot(v, n) * n` for a normalized contact normal `n`. The step-up routine attempts an upward, forward and downward sequence of swept movements.

## Source layout

| File | Responsibility |
| --- | --- |
| [`SourceMovementComponent.h`](Source/HideAndSeek/Public/SourceMovementComponent.h) | Movement settings, saved moves, replicated state and component interface |
| [`SourceMovementComponent.cpp`](Source/HideAndSeek/Private/SourceMovementComponent.cpp) | Simulation, collision, prediction, RPC handling and replay |
| [`PlayerPawn.cpp`](Source/HideAndSeek/Private/PlayerPawn.cpp) | Pawn composition, camera, input bindings and local simulation |
| [`PlayerFPSController.cpp`](Source/HideAndSeek/Private/PlayerFPSController.cpp) | Enhanced Input mapping setup |
| [`HideAndSeek.Build.cs`](Source/HideAndSeek/HideAndSeek.Build.cs) | Unreal module dependencies |

The original `HideAndSeek` module name is preserved to retain class and asset references.

## Design trade-offs and limitations

This is a prototype, not a production multiplayer movement framework. Remote pawns currently snap to authoritative states instead of interpolating. The network protocol does not yet capture historical yaw and crouch state in each saved move; input/timing validation, packet-loss handling and correction behavior need further qualification. The component's replication configuration also needs to be confirmed in the restored project.

See [engineering notes and validation plan](docs/engineering-notes.md) for the specific limitations visible in the source and a proposed runtime test matrix.

## Build context

Recovered asset metadata identifies Unreal Engine 5.7. The C++ module depends on Core, CoreUObject, Engine, InputCore and EnhancedInput. To run it, the missing project descriptor and build targets must be restored or recreated, along with compatible input assets, pawn/controller configuration and a test map. This repository is not a standalone buildable Unreal project. See [restoration notes](docs/restoration.md).
