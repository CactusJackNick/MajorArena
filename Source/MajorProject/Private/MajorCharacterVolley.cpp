#include "MajorCharacterBase.h"

#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"

namespace
{
	bool HasClearArrowPath(UWorld& World, const FVector& Start, const FVector& End,
		const AActor& Shooter, const AActor& Target)
	{
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(HomingVolleyVisibility), false, &Shooter);
		FHitResult Hit;
		return !World.LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query)
			|| Hit.GetActor() == &Target;
	}
}

bool AMajorCharacterBase::FireHomingVolley(TSubclassOf<ACharacter> EnemyClass, TSubclassOf<AActor> ArrowClass)
{
	TArray<ACharacter*> Enemies;
	const TArray<ACharacter*> Targets = FindHomingVolleyTargets(EnemyClass, Enemies);
	bool bLaunched = false;
	for (ACharacter* Target : Targets)
	{
		bLaunched |= LaunchHomingVolleyAtTarget(Target, ArrowClass, Enemies);
	}
	return bLaunched;
}

TArray<ACharacter*> AMajorCharacterBase::FindHomingVolleyTargets(TSubclassOf<ACharacter> EnemyClass,
	TArray<ACharacter*>& Enemies) const
{
	Enemies.Reset();
	TArray<ACharacter*> Targets;
	const APlayerController* Player = Cast<APlayerController>(GetController());
	UWorld* World = GetWorld();
	if (!World || !Player || !EnemyClass || !GetActorEnableCollision())
	{
		return Targets;
	}

	int32 ViewWidth, ViewHeight;
	Player->GetViewportSize(ViewWidth, ViewHeight);
	FVector CameraLocation;
	FRotator CameraRotation;
	Player->GetPlayerViewPoint(CameraLocation, CameraRotation);
	const FVector Origin = GetMesh()->GetSocketLocation(TEXT("arrow_socket"));

	// Collect the volley first so spawned arrows cannot affect visibility for subsequent targets.
	for (TActorIterator<ACharacter> It(World, EnemyClass); It; ++It)
	{
		ACharacter* Target = *It;
		if (Target == this || !IsValid(Target) || !Target->GetActorEnableCollision())
		{
			continue;
		}
		Enemies.Add(Target);

		const FVector AimPoint = Target->GetCapsuleComponent()->GetComponentLocation();
		FVector2D Screen;
		if (FVector::DistSquared(Origin, AimPoint) <= FMath::Square(VolleyRange)
			&& Player->ProjectWorldLocationToScreen(AimPoint, Screen)
			&& Screen.X >= 0.f && Screen.X < ViewWidth && Screen.Y >= 0.f && Screen.Y < ViewHeight
			&& HasClearArrowPath(*World, CameraLocation, AimPoint, *this, *Target)
			&& HasClearArrowPath(*World, Origin, AimPoint, *this, *Target))
		{
			Targets.Add(Target);
		}
	}

	return Targets;
}

bool AMajorCharacterBase::LaunchHomingVolleyAtTarget(ACharacter* Target, TSubclassOf<AActor> ArrowClass,
	const TArray<ACharacter*>& Enemies)
{
	UWorld* World = GetWorld();
	if (!World || !ArrowClass || !GetActorEnableCollision() || !IsValid(Target) || !Target->GetActorEnableCollision())
	{
		return false;
	}

	const FVector Origin = GetMesh()->GetSocketLocation(TEXT("arrow_socket"));
	const FVector ToTarget = Target->GetCapsuleComponent()->GetComponentLocation() - Origin;
	const float LaunchSpeed = FMath::Min(VolleyLaunchSpeed, VolleyMaxSpeed);
	// Give nearby targets room for the arrows to turn after the launch spread.
	const float LaunchTime = FMath::Min(VolleyLaunchDuration, ToTarget.Size() / (4.f * LaunchSpeed));
	const FQuat AimRotation = ToTarget.Rotation().Quaternion();

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	bool bLaunched = false;
	for (const float YawOffset : {-VolleySpread, 0.f, VolleySpread})
	{
		const FRotator FanRotation(VolleyLaunchPitch, YawOffset, 0.f);
		const FQuat LaunchRotation = AimRotation * FanRotation.Quaternion();
		AActor* Arrow = World->SpawnActor<AActor>(ArrowClass, Origin, LaunchRotation.Rotator(), SpawnParams);
		if (!IsValid(Arrow))
		{
			continue;
		}

		UProjectileMovementComponent* Movement = Arrow->FindComponentByClass<UProjectileMovementComponent>();
		if (!Movement || !Movement->UpdatedComponent)
		{
			Arrow->Destroy();
			continue;
		}

		if (UPrimitiveComponent* Collision = Cast<UPrimitiveComponent>(Movement->UpdatedComponent))
		{
			Collision->IgnoreActorWhenMoving(this, true);
			Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
			for (ACharacter* Enemy : Enemies)
			{
				if (IsValid(Enemy) && Enemy != Target)
				{
					Collision->IgnoreActorWhenMoving(Enemy, true);
				}
			}
		}
		Movement->bIsHomingProjectile = false;
		Movement->HomingTargetComponent.Reset();
		Movement->ProjectileGravityScale = 0.f;
		Movement->bRotationFollowsVelocity = true;
		Movement->MaxSpeed = VolleyMaxSpeed;
		Movement->Velocity = LaunchRotation.GetForwardVector() * LaunchSpeed;
		Arrow->SetLifeSpan(VolleyLifetime);
		VolleyArrows.Add({Arrow, Target, Movement, LaunchTime});
		Arrow->OnActorBeginOverlap.AddDynamic(this, &AMajorCharacterBase::OnVolleyArrowOverlap);
		bLaunched = true;
	}

	return bLaunched;
}

void AMajorCharacterBase::OnVolleyArrowOverlap(AActor* Arrow, AActor* OtherActor)
{
	const FVolleyArrow* Flight = VolleyArrows.FindByPredicate([Arrow](const FVolleyArrow& Candidate)
	{
		return Candidate.Arrow.Get() == Arrow;
	});

	if (Flight && Flight->Target.Get() == OtherActor)
	{
		// The arrow Blueprint processes its component overlap damage before this notification.
		Arrow->Destroy();
	}
}

void AMajorCharacterBase::UpdateHomingVolley(float DeltaTime)
{
	for (int32 Index = VolleyArrows.Num() - 1; Index >= 0; --Index)
	{
		FVolleyArrow& Flight = VolleyArrows[Index];
		AActor* Arrow = Flight.Arrow.Get();
		ACharacter* Target = Flight.Target.Get();
		UProjectileMovementComponent* Movement = Flight.Movement.Get();
		if (!Arrow || !Target || !Target->GetActorEnableCollision() || !Movement || !Movement->UpdatedComponent)
		{
			if (Arrow)
			{
				Arrow->Destroy();
			}
			VolleyArrows.RemoveAtSwap(Index);
			continue;
		}

		const float TrackingTime = DeltaTime - FMath::Max(Flight.LaunchTimeRemaining, 0.f);
		Flight.LaunchTimeRemaining = FMath::Max(Flight.LaunchTimeRemaining - DeltaTime, 0.f);
		if (TrackingTime <= 0.f)
		{
			continue;
		}

		const FVector Start = Movement->UpdatedComponent->GetComponentLocation();
		const FVector AimPoint = Target->GetCapsuleComponent()->GetComponentLocation();
		const FVector ToTarget = AimPoint - Start;
		const FVector DesiredDirection = ToTarget.GetSafeNormal();
		const float CurrentSpeed = Movement->Velocity.Size();
		const FVector CurrentDirection = Movement->Velocity.GetSafeNormal();
		const float Speed = FMath::Min(CurrentSpeed + VolleyAcceleration * TrackingTime, Movement->MaxSpeed);
		const float TurnRate = ToTarget.SizeSquared() < FMath::Square(200.f)
			? VolleyTurnRate * 2.f : VolleyTurnRate;
		Movement->Velocity = FMath::VInterpNormalRotationTo(CurrentDirection, DesiredDirection, TrackingTime, TurnRate)
			* Speed;
	}
}
