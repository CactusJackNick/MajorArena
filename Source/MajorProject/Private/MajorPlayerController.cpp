#include "MajorPlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

void AMajorPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	// The player and mutants share a character base. Apply tuning only to the player.
	if (ACharacter* PlayerCharacter = GetCharacter())
	{
		if (UCharacterMovementComponent* Movement = PlayerCharacter->GetCharacterMovement())
		{
			Movement->MaxAcceleration = GroundAcceleration;
			Movement->BrakingDecelerationWalking = GroundBraking;
		}
	}
}

void AMajorPlayerController::BeginPlay()
{
	Super::BeginPlay();
	// Set input mode to Game Only
	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);

	// Ensure mouse cursor is hidden during gameplay
	bShowMouseCursor = false;
	//GameModeRef = Cast<AMajorGameModeBase>(GetWorld()->GetAuthGameMode());
}

void AMajorPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (IsSprinting && !IsMovingForward())
	{
		RequestSprintEnd();
	}
}

void AMajorPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (InputComponent)
	{
		InputComponent->BindAction(TEXT("Jump"), EInputEvent::IE_Pressed, this, &AMajorPlayerController::RequestJump);
		InputComponent->BindAction(TEXT("Crouch"), EInputEvent::IE_Pressed, this, &AMajorPlayerController::RequestCrouch);

		// BP_CharacterBase handles sprint input and calls RequestSprintStart/End.

		InputComponent->BindAxis(TEXT("LookUp"), this, &AMajorPlayerController::RequestLookUp);
		InputComponent->BindAxis(TEXT("LookRight"), this, &AMajorPlayerController::RequestLookRight);
		InputComponent->BindAxis(TEXT("LookUpRate"), this, &AMajorPlayerController::RequestStickPitch);
		InputComponent->BindAxis(TEXT("LookRightRate"), this, &AMajorPlayerController::RequestStickYaw);
	}
}


void AMajorPlayerController::RequestMoveForward(float AxisValue)
{
	APawn* ControlledPawn = GetPawn();
	if (AxisValue != 0.f && IsValid(ControlledPawn))
	{
		FRotator const ControlSpaceRot = GetControlRotation();
		// transform to world space and add it
		ControlledPawn->AddMovementInput(FRotationMatrix(ControlSpaceRot).GetScaledAxis(EAxis::X), AxisValue);
	}
}

void AMajorPlayerController::RequestMoveRight(float AxisValue)
{
	APawn* ControlledPawn = GetPawn();
	if (AxisValue != 0.f && IsValid(ControlledPawn))
	{
		FRotator const ControlSpaceRot = GetControlRotation();
		// transform to world space and add it
		ControlledPawn->AddMovementInput(FRotationMatrix(ControlSpaceRot).GetScaledAxis(EAxis::Y), AxisValue);
	}
}

void AMajorPlayerController::RequestLookUp(float AxisValue)
{
	AddPitchInput(AxisValue * MouseSensitivity);
}

void AMajorPlayerController::RequestLookRight(float AxisValue)
{
	AddYawInput(AxisValue * MouseSensitivity);
}

void AMajorPlayerController::RequestStickPitch(float AxisValue)
{
	AddPitchInput(AxisValue * BaseLookUpRate * GetWorld()->GetDeltaSeconds());
}

void AMajorPlayerController::RequestStickYaw(float AxisValue)
{
	AddYawInput(AxisValue * BaseLookRightRate * GetWorld()->GetDeltaSeconds());
}

void AMajorPlayerController::RequestJump()
{

	if (GetCharacter())
	{
		GetCharacter()->Jump();
	}
}

void AMajorPlayerController::RequestCrouch()
{
	ACharacter* ControlledCharacter = GetCharacter();
	if (!IsValid(ControlledCharacter))
	{
		return;
	}

	UCharacterMovementComponent* Movement = ControlledCharacter->GetCharacterMovement();
	if (!IsValid(Movement) || !Movement->IsMovingOnGround())
	{
		return;
	}

	if (ControlledCharacter->bIsCrouched)
	{
		ControlledCharacter->UnCrouch();
	}
	else
	{
		ControlledCharacter->Crouch();
	}
}

void AMajorPlayerController::RequestSprintStart()
{
	ACharacter* ControlledCharacter = GetCharacter();
	if (!IsValid(ControlledCharacter) || !IsMovingForward())
	{
		return;
	}

	UCharacterMovementComponent* Movement = ControlledCharacter->GetCharacterMovement();
	if (IsValid(Movement))
	{
		Movement->MaxWalkSpeed = SprintSpeed;
		IsSprinting = true;
	}
}

void AMajorPlayerController::RequestSprintEnd()
{
	IsSprinting = false;
	ACharacter* ControlledCharacter = GetCharacter();
	if (IsValid(ControlledCharacter))
	{
		UCharacterMovementComponent* Movement = ControlledCharacter->GetCharacterMovement();
		if (IsValid(Movement))
		{
			Movement->MaxWalkSpeed = WalkSpeed;
		}
	}
}


bool AMajorPlayerController::IsMovingForward() const
{
	const APawn* ControlledPawn = GetPawn();
	if (!IsValid(ControlledPawn))
	{
		return false;
	}

	const FVector CameraForward = FRotator(0.f, GetControlRotation().Yaw, 0.f).Vector();
	const FVector Input = ControlledPawn->GetPendingMovementInputVector();
	const FVector Direction = Input.IsNearlyZero() ? ControlledPawn->GetLastMovementInputVector() : Input;
	return FVector::DotProduct(Direction.GetSafeNormal2D(), CameraForward) > 0.65f;
}
