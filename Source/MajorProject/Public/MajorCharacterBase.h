// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MajorCharacterBase.generated.h"

class UProjectileMovementComponent;

UCLASS()
class MAJORPROJECT_API AMajorCharacterBase : public ACharacter
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AMajorCharacterBase();

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	bool FireHomingVolley(TSubclassOf<ACharacter> EnemyClass, TSubclassOf<AActor> ArrowClass);

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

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

	UFUNCTION()
	void OnVolleyArrowOverlap(AActor* Arrow, AActor* OtherActor);
};
