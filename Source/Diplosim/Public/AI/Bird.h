#pragma once

#include "CoreMinimal.h"
#include "AI/AI.h"
#include "Bird.generated.h"

UCLASS()
class DIPLOSIM_API ABird : public AAI
{
	GENERATED_BODY()
	
public:
	ABird();

	virtual void SetupAI(FFactionStruct* Faction = nullptr) override;

	UFUNCTION()
		void Poo();

private:
	int32 GetPooTimer();
};
