// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerFPSController.h"

#include "EnhancedInputSubsystems.h"

void APlayerFPSController::BeginPlay()
{
    Super::BeginPlay();

    if (ULocalPlayer* LP = GetLocalPlayer())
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
