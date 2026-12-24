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
	constexpr float VolleyRangeCm = 3000.f;
	constexpr float VolleySpeedCmPerSecond = 2800.f;
	constexpr float VolleyLifetimeSeconds = 2.f;
	constexpr float LaunchSpreadDegrees = 15.f;
	constexpr float LaunchPitchDegrees = 22.f;
	constexpr float MaxLaunchTimeSeconds = 0.14f;
	constexpr float TurnRateDegreesPerSecond = 540.f;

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
	const APlayerController* Player = Cast<APlayerController>(GetController());
	UWorld* World = GetWorld();
	if (!World || !Player || !EnemyClass || !ArrowClass || !GetActorEnableCollision())
	{
		return false;
	}

	int32 ViewWidth, ViewHeight;
	Player->GetViewportSize(ViewWidth, ViewHeight);
	FVector CameraLocation;
	FRotator CameraRotation;
	Player->GetPlayerViewPoint(CameraLocation, CameraRotation);
	const FVector Origin = GetMesh()->GetSocketLocation(TEXT("arrow_socket"));

	// Collect the volley first so spawned arrows cannot affect visibility for subsequent targets.
	TArray<ACharacter*> Targets;
	TArray<ACharacter*> Enemies;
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
		if (FVector::DistSquared(Origin, AimPoint) <= FMath::Square(VolleyRangeCm)
			&& Player->ProjectWorldLocationToScreen(AimPoint, Screen)
			&& Screen.X >= 0.f && Screen.X < ViewWidth && Screen.Y >= 0.f && Screen.Y < ViewHeight
			&& HasClearArrowPath(*World, CameraLocation, AimPoint, *this, *Target)
			&& HasClearArrowPath(*World, Origin, AimPoint, *this, *Target))
		{
			Targets.Add(Target);
		}
	}

	bool bLaunched = false;
	for (ACharacter* Target : Targets)
	{
		if (!IsValid(Target) || !Target->GetActorEnableCollision())
		{
			continue;
		}

		UCapsuleComponent* TargetCapsule = Target->GetCapsuleComponent();
		const FVector ToTarget = TargetCapsule->GetComponentLocation() - Origin;
		const float LaunchTime = FMath::Min(MaxLaunchTimeSeconds, ToTarget.Size() / (4.f * VolleySpeedCmPerSecond));
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.Instigator = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (const float YawOffset : {-LaunchSpreadDegrees, 0.f, LaunchSpreadDegrees})
		{
			const FQuat AimRotation = ToTarget.Rotation().Quaternion();
			const FRotator FanRotation(LaunchPitchDegrees, YawOffset, 0.f);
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
					if (Enemy != Target)
					{
						Collision->IgnoreActorWhenMoving(Enemy, true);
					}
				}
			}
			Movement->bIsHomingProjectile = false;
			Movement->HomingTargetComponent.Reset();
			Movement->ProjectileGravityScale = 0.f;
			Movement->bRotationFollowsVelocity = true;
			Movement->MaxSpeed = VolleySpeedCmPerSecond;
			Movement->Velocity = LaunchRotation.GetForwardVector() * VolleySpeedCmPerSecond;
			Arrow->SetLifeSpan(VolleyLifetimeSeconds);
			VolleyArrows.Add({Arrow, Target, Movement, LaunchTime});
			Arrow->OnActorBeginOverlap.AddDynamic(this, &AMajorCharacterBase::OnVolleyArrowOverlap);
			bLaunched = true;
		}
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
		const FVector CurrentDirection = Movement->Velocity.GetSafeNormal();
		const float TurnRate = ToTarget.SizeSquared() < FMath::Square(200.f)
			? TurnRateDegreesPerSecond * 2.f : TurnRateDegreesPerSecond;
		Movement->Velocity = FMath::VInterpNormalRotationTo(CurrentDirection, DesiredDirection, TrackingTime, TurnRate)
			* VolleySpeedCmPerSecond;
	}
}
