// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/MovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Net/UnrealNetwork.h"
#include "SourceMovementComponent.generated.h"

/**
 * 
 */

USTRUCT()
struct FSourceSavedMove
{
	GENERATED_BODY()

	UPROPERTY()
	uint32 SequenceId = 0;

	UPROPERTY()
	FVector2D MoveInput = FVector2D::ZeroVector;

	UPROPERTY()
	bool bWantsToJump = false;

	UPROPERTY()
	float DeltaTime = 0.0f;

	// For debugging/replay
	UPROPERTY()
	FVector Position = FVector::ZeroVector;

	UPROPERTY()
	FVector Velocity = FVector::ZeroVector;
};

/**
 * The compact server-authoritative state that the server replicates
 */
USTRUCT()
struct FSourceServerState
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY()
	bool bOnGround = false;

	UPROPERTY()
	uint32 LastProcessedMove = 0;
};

/**
 * Basic movement config
 */
USTRUCT(BlueprintType)
struct FSourceMovementConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float MaxWalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float GroundAcceleration = 8000.f; // units/s^2

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float GroundFriction = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float Gravity = 980.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float JumpImpulse = 420.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float MaxStepHeight = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float AirControl = 0.2f;

	// Crouch
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Crouch")
	float CrouchHalfHeightMultiplier = 0.65f; // standingHalfHeight * multiplier

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Crouch")
	float CrouchTransitionSpeed = 9999.f; // set high for instant; later you can smooth if desired

};


UCLASS()
class HIDEANDSEEK_API USourceMovementComponent : public UMovementComponent
{
    GENERATED_BODY()

public:
    USourceMovementComponent();

    // Called by owning pawn/controller on the local client
    void SimulateMoveLocal(const FVector2D& MoveInput, bool bWantsToJump, float DeltaTime);

    // External “requests”
    void SetCrouchRequested(bool bEnable);

    UFUNCTION(BlueprintCallable, Category = "Movement|Crouch")
    bool IsCrouched() const { return bIsCrouched; }

    UFUNCTION(BlueprintCallable, Category = "Movement")
    FVector GetVelocity() const { return Velocity; } // inherited Velocity

    // Config exposed for tuning
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
    FSourceMovementConfig MovementConfig;

    // Replicated authoritative server state
    UPROPERTY(ReplicatedUsing = OnRep_ServerState)
    FSourceServerState ServerState;

    /*-----------------------------------------------------------------
    --THIS IS THE CLIENT UPDATE RATE (cen be modified but be careful)-- (this is 60hz)
    ___________________________________________________________________
    */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Networking")
    float ClientSendRate = 1.f / 60.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Networking")
    float PositionTolerance = 6.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Networking")
    int32 MaxSavedMoves = 64;

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    // RPC endpoint (keep out of public API)
    UFUNCTION(Server, Unreliable)
    void ServerReceiveMove(uint32 SequenceId, FVector2D MoveInput, bool bWantsToJump, float DeltaTime);

    UFUNCTION()
    void OnRep_ServerState();

private:
    // Core sim pipeline
    void SimulateMove_Internal(const FVector2D& MoveInput, bool bWantsToJump, float DeltaTime);
    void PerformCollisionAndMove(const FVector& Delta, float DeltaTime);
    void ApplyFriction(float DeltaTime);
    void GroundAccelerate(const FVector& WishDir, float WishSpeed, float DeltaTime);
    void AirAccelerate(const FVector& WishDir, float WishSpeed, float DeltaTime);
    bool CheckGrounded() const;
    void StartJump();
    void FinishJumpIfLanded();
    FVector ComputeWishDirection(const FVector2D& MoveInput) const;

    // Crouch
    void UpdateCrouch(float DeltaTime);
    bool CanUncrouch(const UCapsuleComponent* Capsule, float TargetHalfHeightUnscaled) const;
    void ApplyCapsuleHalfHeight(UCapsuleComponent* Capsule, float NewHalfHeightUnscaled);

    // Server processing + reconciliation
    void ServerApplyMove(uint32 SequenceId, const FVector2D& MoveInput, bool bWantsToJump, float DeltaTime);
    void ReapplyPendingMoves(uint32 AckSequence);

    // Prediction state
    TArray<FSourceSavedMove> SavedMoves;
    uint32 NextSequenceId = 1;
    float ClientSendAccum = 0.f;

    // Local movement state
    bool bIsOnGround = false;
    bool bWantsToCrouch = false;
    bool bIsCrouched = false;

    // Cached capsule metrics
    float StandingHalfHeight = -1.f;
    float StandingRadius = -1.f;
};

