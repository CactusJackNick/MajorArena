#include "MajorCharacterBase.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystemComponent.h"
#include "TimerManager.h"

bool AMajorCharacterBase::ShootElementalArrow(TSubclassOf<AMajorElementalArrow> ArrowClass,
	TSubclassOf<AMajorCharacterBase> EnemyClass)
{
	UWorld* World = GetWorld();
	const APlayerController* Player = Cast<APlayerController>(GetController());
	if (!World || !Player || !ArrowClass || !EnemyClass || !GetActorEnableCollision())
	{
		return false;
	}

	const auto Element = ArrowClass.GetDefaultObject()->GetElement();
	const bool bFire = Element == EMajorArrowElement::Fire;
	float& ReadyAt = bFire ? FireBombReadyAt : PoisonSmokeReadyAt;
	const float Now = World->GetTimeSeconds();
	if (ReadyAt > Now)
	{
		return false;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector Origin = GetMesh()->GetSocketLocation(TEXT("arrow_socket"));
	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * 10000.f;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(ElementalArrowAim), false, this);
	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors);
	Query.AddIgnoredActors(AttachedActors);
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, ViewLocation, TraceEnd, ECC_Visibility, Query);
	const FVector AimPoint = bHit ? Hit.ImpactPoint : TraceEnd;
	const FVector ToAim = AimPoint - Origin;
	const FVector Direction = FVector::DotProduct(ToAim, ViewRotation.Vector()) > 0.f
		? ToAim.GetSafeNormal() : ViewRotation.Vector();

	const FTransform ShotTransform(Direction.Rotation(), Origin);
	auto* Arrow = World->SpawnActorDeferred<AMajorElementalArrow>(ArrowClass, ShotTransform, this, this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Arrow)
	{
		return false;
	}

	ReadyAt = Now + (bFire ? FireBombCooldown : PoisonSmokeCooldown);
	Arrow->InitializeShot(EnemyClass, Direction);
	Arrow->FinishSpawning(ShotTransform);
	return true;
}

float AMajorCharacterBase::GetElementalCooldownRemaining(EMajorArrowElement Element) const
{
	const float ReadyAt = Element == EMajorArrowElement::Fire ? FireBombReadyAt : PoisonSmokeReadyAt;
	return GetWorld() ? FMath::Max(0.f, ReadyAt - GetWorld()->GetTimeSeconds()) : 0.f;
}

float AMajorCharacterBase::ScaleOutgoingAttackDamage(float BaseDamage) const
{
	const bool bWeakened = GetWorld() && GetWorld()->GetTimeSeconds() < AttackWeaknessEndsAt;
	return bWeakened ? BaseDamage * AttackDamageMultiplier : BaseDamage;
}

void AMajorCharacterBase::ApplyElementalDamage(float Damage)
{
	if (Damage > 0.f && GetActorEnableCollision())
	{
		ReceiveElementalHealthChange(-Damage);
	}
}

void AMajorCharacterBase::ApplyAttackWeakness(float Reduction, float Duration)
{
	if (GetActorEnableCollision() && Reduction > 0.f && Duration > 0.f)
	{
		AttackDamageMultiplier = 1.f - FMath::Clamp(Reduction, 0.f, 1.f);
		AttackWeaknessEndsAt = GetWorld()->GetTimeSeconds() + Duration;
	}
}

void AMajorCharacterBase::StartBurn(float DamagePerTick, int32 TickCount, float Interval, UParticleSystem* Effect)
{
	if (!GetActorEnableCollision() || DamagePerTick <= 0.f || TickCount <= 0 || Interval <= 0.f)
	{
		return;
	}

	BurnDamagePerTick = DamagePerTick;
	RemainingBurnTicks = TickCount;
	if (Effect && !IsValid(ActiveBurnEffect))
	{
		ActiveBurnEffect = UGameplayStatics::SpawnEmitterAttached(Effect, GetMesh(), NAME_None,
			FVector(0, 0, 35), FRotator::ZeroRotator, FVector(0.65f), EAttachLocation::KeepRelativeOffset, false);
	}
	GetWorldTimerManager().SetTimer(BurnTimer, this, &AMajorCharacterBase::TickBurn, Interval, true);
}

void AMajorCharacterBase::TickBurn()
{
	if (GetActorEnableCollision())
	{
		ApplyElementalDamage(BurnDamagePerTick);
		--RemainingBurnTicks;
	}
	if (!GetActorEnableCollision() || RemainingBurnTicks <= 0)
	{
		StopBurn();
	}
}

void AMajorCharacterBase::StopBurn()
{
	GetWorldTimerManager().ClearTimer(BurnTimer);
	if (IsValid(ActiveBurnEffect))
	{
		ActiveBurnEffect->DestroyComponent();
		ActiveBurnEffect = nullptr;
	}
}

void AMajorCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopBurn();
	Super::EndPlay(EndPlayReason);
}
