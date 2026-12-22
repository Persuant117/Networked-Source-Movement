#include "SourceMovementComponent.h"
#include "SourceMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"

USourceMovementComponent::USourceMovementComponent()
{
    PrimaryComponentTick.bCanEverTick = true;

    // Defaults already set in struct but ensure sensible values
    MovementConfig = FSourceMovementConfig();
}

void USourceMovementComponent::BeginPlay()
{
    Super::BeginPlay();

    if (UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent))
    {
        StandingHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
        StandingRadius = Capsule->GetUnscaledCapsuleRadius();
    }
}

void USourceMovementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);

    DOREPLIFETIME(USourceMovementComponent, ServerState);
}

void USourceMovementComponent::TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (!UpdatedComponent)
    {
        return;
    }

    APawn* OwnerPawn = Cast<APawn>(GetOwner());
    if (!OwnerPawn) return;

    // Only the locally controlled pawn should produce local input-based simulation and send moves.
    bool bIsLocallyControlled = OwnerPawn->IsLocallyControlled();

    // Example: gather input - in practice you should set this externally per frame
    // Here we assume pawn/controller will call SimulateMoveLocal each tick with actual input.
    // But to be robust, we provide fallback: no op if not called.

    // If client, periodically send latest saved move(s) to server
    if (bIsLocallyControlled && GetNetMode() == NM_Client)
    {
        ClientSendAccum += DeltaTime;
        if (ClientSendAccum >= ClientSendRate && SavedMoves.Num() > 0)
        {
            const uint32 LastAck = ServerState.LastProcessedMove;

            for (const FSourceSavedMove& Move : SavedMoves)
            {
                if (Move.SequenceId > LastAck)
                {
                    ServerReceiveMove(Move.SequenceId, Move.MoveInput, Move.bWantsToJump, Move.DeltaTime);
                }
            }

            ClientSendAccum = 0.f;
        }
    }


    // IMPORTANT: component expects SimulateMoveLocal to be called by the owner to perform per-frame local input simulation.
    // If you prefer, call SimulateMoveLocal from Pawn::Tick with your input.
}

void USourceMovementComponent::SimulateMoveLocal(const FVector2D& MoveInput, bool bWantsToJumpIn, float DeltaTime)
{
    if (!UpdatedComponent) return;

    APawn* OwnerPawn = Cast<APawn>(GetOwner());
    if (!OwnerPawn) return;

    // Local simulation: run simulation and store move
    SimulateMove_Internal(MoveInput, bWantsToJumpIn, DeltaTime);

    // Save move for re-simulation after server ack/correction
    FSourceSavedMove Move;
    Move.SequenceId = NextSequenceId++;
    Move.MoveInput = MoveInput;
    Move.bWantsToJump = bWantsToJumpIn;
    Move.DeltaTime = DeltaTime;
    Move.Position = UpdatedComponent->GetComponentLocation();
    Move.Velocity = Velocity;

    SavedMoves.Add(Move);
    if (SavedMoves.Num() > MaxSavedMoves) SavedMoves.RemoveAt(0);
}

void USourceMovementComponent::SetCrouchRequested(bool bEnable)
{
    bWantsToCrouch = bEnable;
}

void USourceMovementComponent::SimulateMove_Internal(const FVector2D& MoveInput, bool bWantsToJumpIn, float DeltaTime)
{
    UpdateCrouch(DeltaTime);

    // Basic pipeline:
    // 1) Compute wishdir and wishspeed
    // 2) Apply gravity
    // 3) Apply friction (if on ground)
    // 4) Accelerate toward wishdir
    // 5) Integrate and move (with sweep/collision)
    // 6) Process jump

    // Update grounded state
    bIsOnGround = CheckGrounded();

    // Convert 2D input to world-space wish dir (based on controller/pawn yaw)
    FVector WishDir = ComputeWishDirection(MoveInput);
    float MoveScale = FMath::Clamp(MoveInput.Size(), 0.f, 1.f);
    float WishSpeed = MovementConfig.MaxWalkSpeed * MoveScale;

    // Gravity
    Velocity.Z -= MovementConfig.Gravity * DeltaTime;

    // Friction
    if (bIsOnGround)
    {
        ApplyFriction(DeltaTime);
    }

    // Acceleration
    if (bIsOnGround)
    {
        GroundAccelerate(WishDir, WishSpeed, DeltaTime);
    }
    else
    {
        AirAccelerate(WishDir, WishSpeed, DeltaTime);
    }

    // Integrate position
    FVector Delta = Velocity * DeltaTime;

    PerformCollisionAndMove(Delta, DeltaTime);

    // Jump handling: if requested and on ground, apply jump impulse
    if (bWantsToJumpIn && bIsOnGround)
    {
        StartJump();
    }

    // Post-move: update on-ground after movement
    bIsOnGround = CheckGrounded();
    FinishJumpIfLanded();
}

void USourceMovementComponent::PerformCollisionAndMove(const FVector& Delta, float DeltaTime)
{
    if (!UpdatedComponent) return;

    FHitResult Hit;
    // Move with sweep
    FQuat NewRot = UpdatedComponent->GetComponentQuat();
    FVector OldLocation = UpdatedComponent->GetComponentLocation();

    // Move with sweep; if Hit occurs, we'll clip velocity along normal
    UpdatedComponent->MoveComponent(Delta, NewRot, true, &Hit);

    if (Hit.bBlockingHit)
    {
        // Slide along surface: remove component into normal
        FVector Normal = Hit.Normal.GetSafeNormal();
        // Project velocity out of the normal
        Velocity = FVector::VectorPlaneProject(Velocity, Normal);

        // tiny step-up attempt if shallow obstacle and step height allowed
        if (FMath::Abs(Hit.ImpactNormal.Z) < 0.9f)
        {
            // try step up
            FVector StepUp = FVector(0.f, 0.f, MovementConfig.MaxStepHeight);
            FHitResult UpHit;
            UpdatedComponent->MoveComponent(StepUp, NewRot, true, &UpHit);
            if (!UpHit.bBlockingHit)
            {
                // forward move after stepping up
                FHitResult ForwardHit;
                UpdatedComponent->MoveComponent(Delta, NewRot, true, &ForwardHit);
                if (!ForwardHit.bBlockingHit)
                {
                    // success: now move down to ground
                    FHitResult DownHit;
                    UpdatedComponent->MoveComponent(-StepUp, NewRot, true, &DownHit);
                    // adjust velocity if we landed on slope
                    if (DownHit.bBlockingHit)
                    {
                        Velocity = FVector::VectorPlaneProject(Velocity, DownHit.Normal);
                    }
                }
                else
                {
                    // didn't clear forward
                    // step back down
                    UpdatedComponent->MoveComponent(-StepUp, NewRot, true, nullptr);
                }
            }
            else
            {
                // couldn't step up
            }
        }
    }
}

void USourceMovementComponent::ApplyFriction(float DeltaTime)
{
    float Speed = FVector(Velocity.X, Velocity.Y, 0.f).Size();
    if (Speed <= 0.f) return;

    float Drop = Speed * MovementConfig.GroundFriction * DeltaTime;
    float NewSpeed = FMath::Max(0.f, Speed - Drop);
    if (NewSpeed != Speed)
    {
        float Scale = NewSpeed / Speed;
        Velocity.X *= Scale;
        Velocity.Y *= Scale;
    }
}

void USourceMovementComponent::GroundAccelerate(const FVector& WishDir, float WishSpeed, float DeltaTime)
{
    // accel = a * dt * wishSpeed
    float CurrSpeed = FVector::DotProduct(Velocity, WishDir);
    float AddSpeed = WishSpeed - CurrSpeed;
    if (AddSpeed <= 0.f) return;
    float AccelSpeed = MovementConfig.GroundAcceleration * DeltaTime * WishDir.Size(); // WishDir size already normalized by compute function
    if (AccelSpeed > AddSpeed) AccelSpeed = AddSpeed;
    Velocity += AccelSpeed * WishDir.GetSafeNormal();
}

void USourceMovementComponent::AirAccelerate(const FVector& WishDir, float WishSpeed, float DeltaTime)
{
    float CurrSpeed = FVector::DotProduct(Velocity, WishDir);
    float AddSpeed = WishSpeed - CurrSpeed;
    if (AddSpeed <= 0.f) return;
    float AccelSpeed = MovementConfig.GroundAcceleration * MovementConfig.AirControl * DeltaTime * WishDir.Size();
    if (AccelSpeed > AddSpeed) AccelSpeed = AddSpeed;
    Velocity += AccelSpeed * WishDir.GetSafeNormal();
}

FVector USourceMovementComponent::ComputeWishDirection(const FVector2D& MoveInput) const
{
    const APawn* OwnerPawn = Cast<APawn>(GetOwner());
    if (!OwnerPawn) return FVector::ZeroVector;

    FRotator YawRot = OwnerPawn->GetActorRotation();
    if (AController* C = OwnerPawn->GetController())
    {
        YawRot = C->GetControlRotation();
    }
    YawRot.Pitch = 0.f;
    YawRot.Roll = 0.f;

    const FVector Forward = FRotationMatrix(YawRot).GetScaledAxis(EAxis::X);
    const FVector Right = FRotationMatrix(YawRot).GetScaledAxis(EAxis::Y);

    // Enhanced Input convention: X=Right, Y=Forward
    FVector Wish = Forward * MoveInput.Y + Right * MoveInput.X;
    Wish.Z = 0.f;
    return Wish.IsNearlyZero() ? FVector::ZeroVector : Wish.GetSafeNormal();
}

void USourceMovementComponent::UpdateCrouch(float DeltaTime)
{
    UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
    if (!Capsule) return;

    if (StandingHalfHeight <= 0.0f || StandingRadius <= 0.0f)
    {
        StandingHalfHeight = Capsule->GetUnscaledCapsuleHalfHeight();
        StandingRadius = Capsule->GetUnscaledCapsuleRadius();
    }

    const float TargetCrouchHalf = StandingHalfHeight * MovementConfig.CrouchHalfHeightMultiplier;
    const float TargetStandHalf = StandingHalfHeight;

    if (bWantsToCrouch && !bIsCrouched)
    {
        ApplyCapsuleHalfHeight(Capsule, TargetCrouchHalf);
        bIsCrouched = true;
    }
    else if (!bWantsToCrouch && bIsCrouched)
    {
        if (CanUncrouch(Capsule, TargetStandHalf))
        {
            ApplyCapsuleHalfHeight(Capsule, TargetStandHalf);
            bIsCrouched = false;
        }
    }
}



bool USourceMovementComponent::CanUncrouch(const UCapsuleComponent* Capsule, float TargetHalfHeightUnscaled) const
{
    if (!Capsule || !UpdatedComponent) return false;

    const float RadiusScaled = Capsule->GetScaledCapsuleRadius();
    const float CurrentHalfScaled = Capsule->GetScaledCapsuleHalfHeight();

    const float ScaleZ = Capsule->GetComponentScale().Z;
    const float TargetHalfScaled = TargetHalfHeightUnscaled * ScaleZ;

    if (TargetHalfScaled <= CurrentHalfScaled + KINDA_SMALL_NUMBER)
    {
        return true;
    }

    const FVector CurrentCenter = UpdatedComponent->GetComponentLocation();
    const float BottomZ = CurrentCenter.Z - CurrentHalfScaled;

    const FVector TargetCenter(CurrentCenter.X, CurrentCenter.Y, BottomZ + TargetHalfScaled);

    FCollisionQueryParams Params(SCENE_QUERY_STAT(UncrouchSweep), false);
    Params.AddIgnoredActor(GetOwner());

    FHitResult Hit;
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(RadiusScaled, TargetHalfScaled);
    const FQuat Rot = UpdatedComponent->GetComponentQuat();

    const bool bHit = GetWorld()->SweepSingleByChannel(
        Hit,
        CurrentCenter,
        TargetCenter,
        Rot,
        ECC_Visibility,
        Shape,
        Params
    );

    return !(bHit && Hit.bBlockingHit);
}

void USourceMovementComponent::ApplyCapsuleHalfHeight(UCapsuleComponent* Capsule, float NewHalfHeightUnscaled)
{
    if (!Capsule || !UpdatedComponent) return;

    const float OldHalfScaled = Capsule->GetScaledCapsuleHalfHeight();

    const float ScaleZ = Capsule->GetComponentScale().Z;
    const float NewHalfScaled = NewHalfHeightUnscaled * ScaleZ;

    const float RadiusUnscaled = Capsule->GetUnscaledCapsuleRadius();
    Capsule->SetCapsuleSize(RadiusUnscaled, NewHalfHeightUnscaled, true);

    const FVector Center = UpdatedComponent->GetComponentLocation();
    const float BottomZ = Center.Z - OldHalfScaled;

    UpdatedComponent->SetWorldLocation(
        FVector(Center.X, Center.Y, BottomZ + NewHalfScaled),
        false,
        nullptr,
        ETeleportType::TeleportPhysics
    );
}


bool USourceMovementComponent::CheckGrounded() const
{
    if (!UpdatedComponent) return false;

    const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
    if (!Capsule) return false;

    const FVector Start = UpdatedComponent->GetComponentLocation();
    const float Radius = Capsule->GetScaledCapsuleRadius();
    const float Half = Capsule->GetScaledCapsuleHalfHeight();

    const float Probe = 8.f;
    const FVector End = Start - FVector(0, 0, Probe);

    FCollisionQueryParams Params(SCENE_QUERY_STAT(GroundCheck), false);
    Params.AddIgnoredActor(GetOwner());

    FHitResult Hit;
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, Half);

    const bool bHit = GetWorld()->SweepSingleByChannel(
        Hit,
        Start,
        End,
        UpdatedComponent->GetComponentQuat(),
        ECC_Visibility,
        Shape,
        Params
    );

    if (!bHit || !Hit.bBlockingHit) return false;

    // Walkable test
    constexpr float WalkableFloorZ = 0.7f;
    return Hit.ImpactNormal.Z >= WalkableFloorZ;
}


void USourceMovementComponent::StartJump()
{
    // Apply immediate upward impulse
    Velocity.Z = MovementConfig.JumpImpulse;
    bIsOnGround = false;

    // For safety: move slightly up to avoid being stuck in ground on the next sweep
    if (UpdatedComponent)
    {
        UpdatedComponent->MoveComponent(FVector(0.f, 0.f, 1.f), UpdatedComponent->GetComponentQuat(), true);
    }
}

void USourceMovementComponent::FinishJumpIfLanded()
{
    if (bIsOnGround && Velocity.Z <= 0.f)
    {
        // when landed, zero vertical velocity
        Velocity.Z = 0.f;
    }
}

void USourceMovementComponent::ServerReceiveMove_Implementation(uint32 SequenceId, FVector2D MoveInput, bool bWantsToJumpIn, float DeltaTime)
{
    if (DeltaTime <= 0.f || DeltaTime > 0.5f) return;

    if (SequenceId <= ServerState.LastProcessedMove)
    {
        return; // already processed
    }

    ServerApplyMove(SequenceId, MoveInput, bWantsToJumpIn, DeltaTime);
}


void USourceMovementComponent::ServerApplyMove(uint32 SequenceId, const FVector2D& MoveInput, bool bWantsToJumpIn, float DeltaTime)
{
    // Server must use authoritative position (UpdatedComponent should be server-side capsule location)
    SimulateMove_Internal(MoveInput, bWantsToJumpIn, DeltaTime);

    // update server state for replication
    ServerState.Location = UpdatedComponent ? UpdatedComponent->GetComponentLocation() : FVector::ZeroVector;
    ServerState.Velocity = Velocity;
    ServerState.bOnGround = bIsOnGround;
    ServerState.LastProcessedMove = SequenceId;

    // Note: replication occurs automatically
}

void USourceMovementComponent::OnRep_ServerState()
{
    // Run on clients when server state changes - reconcile if local predicted state diverges.
    if (!UpdatedComponent) return;

    // If local pawn is locally controlled, we need to reconcile (snap then reapply pending moves)
    APawn* OwnerPawn = Cast<APawn>(GetOwner());
    if (!OwnerPawn) return;

    if (OwnerPawn->IsLocallyControlled())
    {
        FVector ServerLoc = ServerState.Location;
        FVector ClientLoc = UpdatedComponent->GetComponentLocation();
        float Dist = FVector::Dist(ServerLoc, ClientLoc);
        if (Dist > PositionTolerance)
        {
            // Snap to server state
            UpdatedComponent->SetWorldLocation(ServerLoc, false, nullptr, ETeleportType::TeleportPhysics);
            Velocity = ServerState.Velocity;
            bIsOnGround = ServerState.bOnGround;
        }

        // Reapply pending moves that have sequence > last processed by server
        ReapplyPendingMoves(ServerState.LastProcessedMove);
    }
    else
    {
        // For non-local clients, you might want to smooth/interpolate to ServerState for remote players
        // For now, immediate set (could be improved later)
        if (UpdatedComponent)
        {
            UpdatedComponent->SetWorldLocation(ServerState.Location, false, nullptr, ETeleportType::TeleportPhysics);
            Velocity = ServerState.Velocity;
            bIsOnGround = ServerState.bOnGround;
        }
    }
}

void USourceMovementComponent::ReapplyPendingMoves(uint32 AckSequence)
{
    // Remove acknowledged moves and re-simulate the rest (client-side prediction correction)
    int32 IndexToKeep = INDEX_NONE;
    for (int32 i = 0; i < SavedMoves.Num(); ++i)
    {
        if (SavedMoves[i].SequenceId <= AckSequence)
        {
            IndexToKeep = i;
        }
        else
        {
            break;
        }
    }

    // Remove acknowledged entries
    if (IndexToKeep != INDEX_NONE)
    {
        SavedMoves.RemoveAt(0, IndexToKeep + 1);
    }

    // Re-simulate remaining moves
    // First, set state to server authoritative
    if (UpdatedComponent)
    {
        UpdatedComponent->SetWorldLocation(ServerState.Location, false, nullptr, ETeleportType::TeleportPhysics);
    }
    Velocity = ServerState.Velocity;
    bIsOnGround = ServerState.bOnGround;

    for (const FSourceSavedMove& M : SavedMoves)
    {
        SimulateMove_Internal(M.MoveInput, M.bWantsToJump, M.DeltaTime);
    }
}
