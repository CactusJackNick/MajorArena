#include "MajorElementalArrow.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "MajorCharacterBase.h"
#include "NiagaraComponent.h"
#include "Particles/ParticleSystemComponent.h"
#include "TimerManager.h"

AMajorElementalArrow::AMajorElementalArrow()
{
	InitialLifeSpan = 6.f;

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(8.f);
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Collision->SetCollisionObjectType(ECC_WorldDynamic);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Collision->SetGenerateOverlapEvents(true);

	ArrowMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArrowMesh"));
	ArrowMesh->SetupAttachment(Collision);
	ArrowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ArrowTrail = CreateDefaultSubobject<UNiagaraComponent>(TEXT("ArrowTrail"));
	ArrowTrail->SetupAttachment(Collision);

	FlightEffect = CreateDefaultSubobject<UParticleSystemComponent>(TEXT("FlightEffect"));
	FlightEffect->SetupAttachment(Collision);
	FlightEffect->SetRelativeScale3D(FVector(0.35f));

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->SetUpdatedComponent(Collision);
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bForceSubStepping = true;
}

void AMajorElementalArrow::InitializeShot(TSubclassOf<AMajorCharacterBase> InEnemyClass, const FVector& Direction)
{
	EnemyClass = InEnemyClass;
	ShotDirection = Direction;
}

void AMajorElementalArrow::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	Collision->IgnoreActorWhenMoving(GetOwner(), true);
	Collision->OnComponentBeginOverlap.AddDynamic(this, &AMajorElementalArrow::OnArrowOverlap);
	ProjectileMovement->OnProjectileStop.AddDynamic(this, &AMajorElementalArrow::OnProjectileStop);
	ProjectileMovement->ProjectileGravityScale = GravityScale;
	ProjectileMovement->Velocity = ShotDirection * LaunchSpeed;
}

void AMajorElementalArrow::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CloudTimer);
	if (IsValid(Smoke))
	{
		Smoke->DestroyComponent();
	}
	Super::EndPlay(EndPlayReason);
}

bool AMajorElementalArrow::IsEnemy(const AActor* Actor) const
{
	return IsValid(Actor) && Actor != GetOwner() && Actor->GetActorEnableCollision() && EnemyClass
		&& Actor->IsA(EnemyClass);
}

TArray<AMajorCharacterBase*> AMajorElementalArrow::FindEnemiesInEffect(const FVector& Center) const
{
	TArray<AMajorCharacterBase*> Targets;
	if (!EnemyClass)
	{
		return Targets;
	}

	for (TActorIterator<AMajorCharacterBase> It(GetWorld(), EnemyClass); It; ++It)
	{
		AMajorCharacterBase* Enemy = *It;
		if (IsEnemy(Enemy) && FVector::DistSquared(Center, Enemy->GetActorLocation()) <= FMath::Square(EffectRadius))
		{
			Targets.Add(Enemy);
		}
	}
	return Targets;
}

void AMajorElementalArrow::OnArrowOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*,
	int32, bool, const FHitResult&)
{
	if (IsEnemy(OtherActor))
	{
		Impact(GetActorLocation(), Cast<AMajorCharacterBase>(OtherActor));
	}
}

void AMajorElementalArrow::OnProjectileStop(const FHitResult& Hit)
{
	Impact(Hit.Location + Hit.ImpactNormal * 8.f,
		IsEnemy(Hit.GetActor()) ? Cast<AMajorCharacterBase>(Hit.GetActor()) : nullptr);
}

void AMajorElementalArrow::Impact(const FVector& Location, AMajorCharacterBase* DirectTarget)
{
	if (bImpacted)
	{
		return;
	}
	bImpacted = true;
	SetActorEnableCollision(false);
	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Deactivate();
	ArrowMesh->SetVisibility(false);
	ArrowTrail->Deactivate();
	FlightEffect->Deactivate();

	if (ImpactEffect)
	{
		Smoke = UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), ImpactEffect, Location,
			FRotator::ZeroRotator, FVector(ImpactEffectScale));
	}

	if (Element == EMajorArrowElement::Fire)
	{
		TArray<AMajorCharacterBase*> Targets = FindEnemiesInEffect(Location);
		if (IsEnemy(DirectTarget))
		{
			Targets.AddUnique(DirectTarget);
		}
		for (AMajorCharacterBase* Enemy : Targets)
		{
			Enemy->ApplyElementalDamage(BlastDamage);
			Enemy->StartBurn(BurnTickDamage, BurnTickCount, BurnTickInterval, BurnEffect);
		}
		// The blast's emitter plays out independently of the arrow.
		Smoke = nullptr;
		Destroy();
		return;
	}

	CloudCenter = Location;
	SetActorLocation(CloudCenter);
	SetLifeSpan(CloudDuration);
	PulsePoison();
	GetWorldTimerManager().SetTimer(CloudTimer, this, &AMajorElementalArrow::PulsePoison, PoisonTickInterval, true);
}

void AMajorElementalArrow::PulsePoison()
{
	for (AMajorCharacterBase* Enemy : FindEnemiesInEffect(CloudCenter))
	{
		Enemy->ApplyElementalDamage(PoisonTickDamage);
		Enemy->ApplyAttackWeakness(AttackDamageReduction, WeaknessDuration);
	}
}
