// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MajorPlayerController.generated.h"


UCLASS()
class MAJORPROJECT_API AMajorPlayerController : public APlayerController
{
	GENERATED_BODY()
public:

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	void SetupInputComponent() override;

	void RequestMoveForward(float AxisValue);
	void RequestMoveRight(float AxisValue);
	void RequestLookUp(float AxisValue);
	void RequestLookRight(float AxisValue);
	void RequestStickPitch(float AxisValue);
	void RequestStickYaw(float AxisValue);

	void RequestJump();
	void RequestCrouch();

	UFUNCTION(BlueprintCallable, Category = "Input")
	void RequestSprintStart();
	
	UFUNCTION(BlueprintCallable, Category = "Input")
	void RequestSprintEnd();

	// Match the old mouse response at 60 FPS. Mouse axes already report displacement.
	UPROPERTY(EditDefaultsOnly, Category = "Look", meta = (ClampMin = "0.0"))
	float MouseSensitivity = 1.5f;

	// Stick pitch rate in degrees per second.
	UPROPERTY(EditAnywhere, Category = "Look")
	float BaseLookUpRate = 90.0f;

	// Stick yaw rate in degrees per second.
	UPROPERTY(EditAnywhere, Category = "Look")
	float BaseLookRightRate = 90.0f;

	//used to determine flick of axis
	//float LastDelta = 0.0f;
	float LastAxis = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Input")
	float FlickThreshold = 0.75f;

protected:
	virtual void OnPossess(APawn* InPawn) override;

	UPROPERTY(EditDefaultsOnly, Category = "Movement", meta = (ClampMin = "0.0"))
	float GroundAcceleration = 3200.f;

	UPROPERTY(EditDefaultsOnly, Category = "Movement", meta = (ClampMin = "0.0"))
	float GroundBraking = 2800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float WalkSpeed = 600.0f;

	float MaxWalkSpeed = 600.f;
	float SprintSpeed = 900.f;

	// Utility for checking if moving forward
	bool IsMovingForward() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	bool IsSprinting = false;

};
