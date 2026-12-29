// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MajorElementalArrow.h"
#include "MajorCharacterBase.generated.h"

class UProjectileMovementComponent;
class UParticleSystemComponent;
class UParticleSystem;

UCLASS()
class MAJORPROJECT_API AMajorCharacterBase : public ACharacter
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AMajorCharacterBase();

	UFUNCTION(BlueprintCallable, Category = "Abilities|Homing Volley")
	bool FireHomingVolley(TSubclassOf<ACharacter> EnemyClass, TSubclassOf<AActor> ArrowClass);

	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Abilities|Homing Volley")
	TArray<ACharacter*> FindHomingVolleyTargets(TSubclassOf<ACharacter> EnemyClass, TArray<ACharacter*>& Enemies) const;

	UFUNCTION(BlueprintCallable, Category = "Abilities|Homing Volley")
	bool LaunchHomingVolleyAtTarget(ACharacter* Target, TSubclassOf<AActor> ArrowClass, const TArray<ACharacter*>& Enemies);

	UFUNCTION(BlueprintCallable, Category = "Abilities|Elemental Arrows")
	bool ShootElementalArrow(TSubclassOf<AMajorElementalArrow> ArrowClass, TSubclassOf<AMajorCharacterBase> EnemyClass);

	UFUNCTION(BlueprintPure, Category = "Abilities|Elemental Arrows")
	float GetElementalCooldownRemaining(EMajorArrowElement Element) const;

	UFUNCTION(BlueprintPure, Category = "Combat|Status Effects")
	float ScaleOutgoingAttackDamage(float BaseDamage) const;

	void ApplyElementalDamage(float Damage);
	void StartBurn(float DamagePerTick, int32 TickCount, float Interval, UParticleSystem* Effect);
	void ApplyAttackWeakness(float Reduction, float Duration);

protected:
	UFUNCTION(BlueprintImplementableEvent, Category = "Combat|Status Effects")
	void ReceiveElementalHealthChange(float Amount);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Fire Bomb", meta = (ClampMin = "0.0", Units = "s"))
	float FireBombCooldown = 8.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Poison Smoke", meta = (ClampMin = "0.0", Units = "s"))
	float PoisonSmokeCooldown = 12.f;

	// Shared by the ability lockout timer and the action-bar display.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley", meta = (ClampMin = "0.0", Units = "s"))
	float HomingVolleyCooldown = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley", meta = (ClampMin = "1.0", Units = "cm"))
	float VolleyRange = 3000.f;

	// Speed in cm/s while the arrows fan out.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "1.0"))
	float VolleyLaunchSpeed = 850.f;

	// Maximum speed in cm/s after the arrows start homing.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "1.0"))
	float VolleyMaxSpeed = 2000.f;

	// Speed gained each second while homing, in cm/s².
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "0.0"))
	float VolleyAcceleration = 2600.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "0.0", Units = "s"))
	float VolleyLaunchDuration = 0.26f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "0.0", ClampMax = "60.0", Units = "deg"))
	float VolleySpread = 15.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "-45.0", ClampMax = "60.0", Units = "deg"))
	float VolleyLaunchPitch = 22.f;

	// Homing turn rate in degrees per second.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "1.0"))
	float VolleyTurnRate = 420.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Abilities|Homing Volley|Flight", meta = (ClampMin = "0.1", Units = "s"))
	float VolleyLifetime = 4.f;

	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

private:
	struct FVolleyArrow
	{
		TWeakObjectPtr<AActor> Arrow;
		TWeakObjectPtr<ACharacter> Target;
		TWeakObjectPtr<UProjectileMovementComponent> Movement;
		float LaunchTimeRemaining;
	};

	int32 LastDodgeMontageInstance = INDEX_NONE;
	TArray<FVolleyArrow> VolleyArrows;
	void UpdateHomingVolley(float DeltaTime);

	float FireBombReadyAt = 0.f;
	float PoisonSmokeReadyAt = 0.f;
	float AttackWeaknessEndsAt = 0.f;
	float AttackDamageMultiplier = 1.f;
	float BurnDamagePerTick = 0.f;
	int32 RemainingBurnTicks = 0;
	FTimerHandle BurnTimer;

	UPROPERTY()
	TObjectPtr<UParticleSystemComponent> ActiveBurnEffect;

	void TickBurn();
	void StopBurn();

	UFUNCTION()
	void OnVolleyArrowOverlap(AActor* Arrow, AActor* OtherActor);
};
