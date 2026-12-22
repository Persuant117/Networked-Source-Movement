// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerPawn.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"

APlayerPawn::APlayerPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = true;
    SetReplicateMovement(false);

    //ServerReplicationRates (Can be modified but be careful)
    NetUpdateFrequency = 20.f;
    MinNetUpdateFrequency = 10.f;

    CapsuleComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
    CapsuleComponent->InitCapsuleSize(34.f, 88.f);
    CapsuleComponent->SetCollisionProfileName(TEXT("Pawn"));
    SetRootComponent(CapsuleComponent);

    MeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
    MeshComponent->SetupAttachment(CapsuleComponent);
    MeshComponent->SetRelativeLocation(FVector(0.f, 0.f, -88.f)); // adjust to taste
    MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    SourceMovementComponent = CreateDefaultSubobject<USourceMovementComponent>(TEXT("SourceMovement"));
    SourceMovementComponent->SetUpdatedComponent(CapsuleComponent);

    SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
    SpringArm->SetupAttachment(CapsuleComponent);
    SpringArm->bUsePawnControlRotation = true;

    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(SpringArm);
    Camera->bUsePawnControlRotation = false;

    // Aim direction comes from controller (camera), so pawn doesn't need to rotate with controller automatically:
    bUseControllerRotationYaw = false;

}

void APlayerPawn::BeginPlay()
{
    Super::BeginPlay();
}

void APlayerPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    // Convert input to Vector2D and call movement simulate each tick
    FVector2D MoveInput(ForwardInput, RightInput);
    if (SourceMovementComponent && IsLocallyControlled())
    {
        SourceMovementComponent->SimulateMoveLocal(MoveInput, bJumpPressed, DeltaSeconds);
        // clear bJumpPressed if you want one-shot jumps
        bJumpPressed = false;
    }
}

void APlayerPawn::MoveForward(float Val) { ForwardInput = Val; }
void APlayerPawn::MoveRight(float Val) { RightInput = Val; }
void APlayerPawn::JumpPressed() { bJumpPressed = true; }

void APlayerPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);

    APlayerController* PC = Cast<APlayerController>(GetController());
    if (PC)
    {
        if (ULocalPlayer* LP = PC->GetLocalPlayer())
        {
            if (UEnhancedInputLocalPlayerSubsystem* Subsys = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
            {
                if (IMC_Player)
                {
                    Subsys->AddMappingContext(IMC_Player, 0);
                }
            }
        }
    }

    UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    check(EIC);

    if (IA_Move)   EIC->BindAction(IA_Move, ETriggerEvent::Triggered, this, &APlayerPawn::Input_Move);
    if (IA_Look)   EIC->BindAction(IA_Look, ETriggerEvent::Triggered, this, &APlayerPawn::Input_Look);

    if (IA_Jump)
    {
        EIC->BindAction(IA_Jump, ETriggerEvent::Started, this, &APlayerPawn::Input_JumpPressed);
        // optional: stop holding jump
        EIC->BindAction(IA_Jump, ETriggerEvent::Completed, this, &APlayerPawn::Input_JumpPressed);
    }

    if (IA_Crouch)
    {
        EIC->BindAction(IA_Crouch, ETriggerEvent::Started, this, &APlayerPawn::Input_CrouchPressed);
        EIC->BindAction(IA_Crouch, ETriggerEvent::Completed, this, &APlayerPawn::Input_CrouchReleased);
    }
}

void APlayerPawn::Input_Move(const FInputActionValue& Value)
{
    const FVector2D V = Value.Get<FVector2D>();

    RightInput = V.X;
    ForwardInput = V.Y;
}

void APlayerPawn::Input_Look(const FInputActionValue& Value)
{
    const FVector2D V = Value.Get<FVector2D>();
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        PC->AddYawInput(V.X);
        PC->AddPitchInput(V.Y);
    }
}

void APlayerPawn::Input_JumpPressed(const FInputActionValue& Value)
{
    // If you want jump to be a "tap", this is fine
    bJumpPressed = Value.Get<bool>();
}

void APlayerPawn::Input_CrouchPressed(const FInputActionValue& Value)
{
    if (SourceMovementComponent)
    {
        SourceMovementComponent->SetCrouchRequested(true);
    }
}

void APlayerPawn::Input_CrouchReleased(const FInputActionValue& Value)
{
    if (SourceMovementComponent)
    {
        SourceMovementComponent->SetCrouchRequested(false);
    }
}



