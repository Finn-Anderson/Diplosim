#pragma once

#include "CoreMinimal.h"
#include "Universal/DiplosimUniversalTypes.h"
#include "AI/AI.h"
#include "Enemy.generated.h"

UCLASS()
class DIPLOSIM_API AEnemy : public AAI
{
	GENERATED_BODY()
	
public:
	AEnemy();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
		class UNiagaraComponent* ZapComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
		FVector SpawnLocation;

	UPROPERTY()
		EEnemyTypes EnemyType;

	void Zap(FVector Location);

	void SetEnemyType(EEnemyTypes Type);
};
