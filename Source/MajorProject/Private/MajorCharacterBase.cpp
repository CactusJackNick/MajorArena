#include "MajorCharacterBase.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

namespace
{
	const FName DodgeRollSource(TEXT("DodgeRollTravel"));

	struct FDodgeRoll
	{
		const TCHAR* MontagePath;
		float Forward;
		float Right;
	};

	const FDodgeRoll DodgeRolls[] =
	{
		{TEXT("/Game/Characters/Archer/Animations/DodgeRoll/DodgeRoll_Montage.DodgeRoll_Montage"), 1.f, 0.f},
		{TEXT("/Game/Characters/Archer/Animations/DodgeRoll/Dodge_L_InPlace_Montage.Dodge_L_InPlace_Montage"), 0.f, -1.f},
		{TEXT("/Game/Characters/Archer/Animations/DodgeRoll/Dodge_R_InPlace_Montage.Dodge_R_InPlace_Montage"), 0.f, 1.f},
		{TEXT("/Game/Characters/Archer/Animations/DodgeRoll/Dodge_B_InPlace_Montage.Dodge_B_InPlace_Montage"), -1.f, 0.f},
	};

	void UpdateDodgeRoll(ACharacter& Character, int32& LastDodgeMontageInstance)
	{
		auto* Movement = Character.GetCharacterMovement();
		auto* Anim = Character.GetMesh()->GetAnimInstance();
		auto* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
		const FDodgeRoll* Dodge = nullptr;
		if (Montage)
		{
			const FString MontagePath = Montage->GetPathName();
			for (const FDodgeRoll& Candidate : DodgeRolls)
			{
				if (MontagePath == Candidate.MontagePath)
				{
					Dodge = &Candidate;
					break;
				}
			}
		}

		if (Movement->GetRootMotionSource(DodgeRollSource).IsValid())
		{
			if (!Dodge || !Movement->IsMovingOnGround())
			{
				Movement->RemoveRootMotionSource(DodgeRollSource);
			}
			return;
		}
		if (!Dodge || !Movement->IsMovingOnGround())
		{
			return;
		}

		const FAnimMontageInstance* Instance = Anim->GetActiveInstanceForMontage(Montage);
		constexpr float StartTime = 0.06f;
		const float Position = Anim->Montage_GetPosition(Montage);
		const float Rate = Anim->Montage_GetEffectivePlayRate(Montage);
		// The Blueprint ends the roll at 0.8 seconds and shorter montages can end sooner.
		constexpr float MaxRollTime = 0.77f;
		const float TravelTime = Rate > 0.f
			? FMath::Min3(0.68f, (Montage->GetPlayLength() - Position - 0.03f) / Rate, MaxRollTime - Position / Rate)
			: 0.f;
		if (!Instance || Instance->GetInstanceID() == LastDodgeMontageInstance
			|| Position < StartTime || TravelTime < 0.15f)
		{
			return;
		}

		auto Force = MakeShared<FRootMotionSource_ConstantForce>();
		Force->InstanceName = DodgeRollSource;
		Force->Priority = 500;
		Force->AccumulateMode = ERootMotionAccumulateMode::Override;
		Force->Duration = TravelTime;

		constexpr float DodgeDistanceCm = 550.f;
		const FVector DodgeDirection = Character.GetActorForwardVector() * Dodge->Forward
			+ Character.GetActorRightVector() * Dodge->Right;
		Force->Force = DodgeDirection.GetSafeNormal2D() * (DodgeDistanceCm / Force->Duration);
		Force->StrengthOverTime = NewObject<UCurveFloat>(&Character);
		auto& Curve = Force->StrengthOverTime->FloatCurve;
		// Area under this piecewise-linear speed curve is one.
		Curve.AddKey(0.f, 0.f);
		Curve.AddKey(0.32f, 2.f);
		Curve.AddKey(1.f, 0.f);
		Force->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
		Force->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
		Movement->ApplyRootMotionSource(Force);
		LastDodgeMontageInstance = Instance->GetInstanceID();
	}
}

AMajorCharacterBase::AMajorCharacterBase()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AMajorCharacterBase::BeginPlay()
{
	Super::BeginPlay();
}

void AMajorCharacterBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateHomingVolley(DeltaTime);
	if (IsPlayerControlled())
	{
		UpdateDodgeRoll(*this, LastDodgeMontageInstance);
	}
}

void AMajorCharacterBase::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
}
