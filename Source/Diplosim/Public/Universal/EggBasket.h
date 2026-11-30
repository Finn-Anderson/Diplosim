#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Map/Grid.h"
#include "EggBasket.generated.h"

UCLASS()
class DIPLOSIM_API AEggBasket : public AActor
{
	GENERATED_BODY()
	
public:	
	AEggBasket();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh")
		class UStaticMeshComponent* BasketMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reward")
		class UNiagaraSystem* ConfettiSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reward")
		USoundBase* RewardSound;

	void RedeemReward(class ACamera* Camera);

private:
	TSubclassOf<class AResource> PickReward(class ACamera* Camera);
};
