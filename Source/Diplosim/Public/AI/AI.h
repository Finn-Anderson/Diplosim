#pragma once

#include "CoreMinimal.h"
#include "Universal/DiplosimUniversalTypes.h"
#include "GameFramework/Character.h"
#include "AI.generated.h"

UCLASS()
class DIPLOSIM_API AAI : public AActor
{
	GENERATED_BODY()

public:
	AAI();

protected:
	virtual void BeginPlay() override;

public:
	virtual void SetupAI(FFactionStruct* Faction = nullptr);

	void PlayPassiveAudio();

	void MoveToBroch();

	bool CanReach(AActor* Actor, float Reach, FVector Location = FVector::Zero());

	float GetReach();

	UPROPERTY()
		class ACamera* Camera;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Instance")
		class USceneComponent* RootSceneComponent;

	UPROPERTY()
		float VoicePitch;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
		TArray<class USoundBase*> PassiveAudio;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
		int32 MinPassiveAudioSeconds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound")
		int32 MaxPassiveAudioSeconds;

	// Fighting
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
		class UHealthComponent* HealthComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
		class UAttackComponent* AttackComponent;

	// Movement
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
		class UAIMovementComponent* MovementComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
		TSubclassOf<class UNavigationQueryFilter> NavQueryFilter;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
		class UDiplosimAIController* AIController;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Range")
		float InitialRange;

	UPROPERTY(BlueprintReadOnly, Category = "Range")
		float Range;

	UPROPERTY(BlueprintReadOnly, Category = "Range", meta = (UIMin = 0.0f, UIMax = 100.0f))
		float ReachPercentageOfRange;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawn")
		class UNiagaraSystem* SpawnSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawn")
		class USoundBase* SpawnSound;

	UPROPERTY()
		FLinearColor Colour;

	UPROPERTY()
		float DamageOverlayTimer;

	UPROPERTY()
		bool bWet;

	UPROPERTY()
		double WetTime;

	UPROPERTY()
		bool bSpawn;
};
