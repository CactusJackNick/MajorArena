#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MajorElementalArrow.generated.h"

class AMajorCharacterBase;
class UNiagaraComponent;
class UParticleSystem;
class UParticleSystemComponent;
class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EMajorArrowElement : uint8
{
	Fire,
	Poison
};

UCLASS(Blueprintable)
class MAJORPROJECT_API AMajorElementalArrow : public AActor
{
	GENERATED_BODY()

public:
	AMajorElementalArrow();
	EMajorArrowElement GetElement() const { return Element; }
	void InitializeShot(TSubclassOf<AMajorCharacterBase> InEnemyClass, const FVector& Direction);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ArrowMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UNiagaraComponent> ArrowTrail;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UParticleSystemComponent> FlightEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow")
	EMajorArrowElement Element = EMajorArrowElement::Fire;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Flight", meta = (ClampMin = "1.0"))
	float LaunchSpeed = 3000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Flight", meta = (ClampMin = "0.0"))
	float GravityScale = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Impact", meta = (ClampMin = "1.0"))
	float EffectRadius = 300.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Impact", meta = (ClampMin = "0.01"))
	float ImpactEffectScale = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Impact")
	TObjectPtr<UParticleSystem> ImpactEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Fire", meta = (ClampMin = "0.0", EditCondition = "Element == EMajorArrowElement::Fire", EditConditionHides))
	float BlastDamage = 20.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Fire", meta = (ClampMin = "0.0", EditCondition = "Element == EMajorArrowElement::Fire", EditConditionHides))
	float BurnTickDamage = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Fire", meta = (ClampMin = "1", EditCondition = "Element == EMajorArrowElement::Fire", EditConditionHides))
	int32 BurnTickCount = 5;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Fire", meta = (ClampMin = "0.05", Units = "s", EditCondition = "Element == EMajorArrowElement::Fire", EditConditionHides))
	float BurnTickInterval = 0.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Fire", meta = (EditCondition = "Element == EMajorArrowElement::Fire", EditConditionHides))
	TObjectPtr<UParticleSystem> BurnEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Poison", meta = (ClampMin = "0.0", EditCondition = "Element == EMajorArrowElement::Poison", EditConditionHides))
	float PoisonTickDamage = 4.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Poison", meta = (ClampMin = "0.05", Units = "s", EditCondition = "Element == EMajorArrowElement::Poison", EditConditionHides))
	float PoisonTickInterval = 0.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Poison", meta = (ClampMin = "0.1", Units = "s", EditCondition = "Element == EMajorArrowElement::Poison", EditConditionHides))
	float CloudDuration = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Poison", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "Element == EMajorArrowElement::Poison", EditConditionHides))
	float AttackDamageReduction = 0.30f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elemental Arrow|Poison", meta = (ClampMin = "0.0", Units = "s", EditCondition = "Element == EMajorArrowElement::Poison", EditConditionHides))
	float WeaknessDuration = 2.f;

	virtual void PostInitializeComponents() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY()
	TSubclassOf<AMajorCharacterBase> EnemyClass;

	UPROPERTY()
	TObjectPtr<UParticleSystemComponent> Smoke;

	FTimerHandle CloudTimer;
	FVector ShotDirection = FVector::ForwardVector;
	FVector CloudCenter = FVector::ZeroVector;
	bool bImpacted = false;

	bool IsEnemy(const AActor* Actor) const;
	TArray<AMajorCharacterBase*> FindEnemiesInEffect(const FVector& Center) const;
	void Impact(const FVector& Location, AMajorCharacterBase* DirectTarget);
	void PulsePoison();

	UFUNCTION()
	void OnArrowOverlap(UPrimitiveComponent* Overlapped, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnProjectileStop(const FHitResult& Hit);
};
