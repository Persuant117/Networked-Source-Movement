// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "PlayerFPSController.generated.h"

/**
 * 
 */
UCLASS()
class HIDEANDSEEK_API APlayerFPSController : public APlayerController
{
	GENERATED_BODY()

public:

	UFUNCTION()
	void BeginPlay();

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	UInputMappingContext* IMC_Player;

};
