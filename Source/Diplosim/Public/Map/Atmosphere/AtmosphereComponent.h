#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AtmosphereComponent.generated.h"

USTRUCT(BlueprintType)
struct FCalendarStruct
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Calendar")
		FString Period;

	UPROPERTY(BlueprintReadOnly, Category = "Calendar")
		TArray<int32> Days;

	UPROPERTY(BlueprintReadOnly, Category = "Calendar")
		int32 Index;

	UPROPERTY(BlueprintReadOnly, Category = "Calendar")
		int32 Hour;

	UPROPERTY(BlueprintReadOnly, Category = "Calendar")
		int32 Year;

	FCalendarStruct()
	{
		Period = "Spring";
		Days = {1, 2, 3, 1, 2, 3, 1, 2, 3, 1, 2, 3};
		Index = 0;
		Hour = 6;
		Year = 1;
	}

	void NextDay()
	{
		Index++;

		if (Index == Days.Num()) {
			Index = 0;
			Period = "Spring";
			Year++;
		}
		else if (Days[Index] == 1) {
			if (Period == "Spring")
				Period = "Summer";
			else if (Period == "Summer")
				Period = "Autumn";
			else if (Period == "Autumn")
				Period = "Winter";
		}
	}
};

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class DIPLOSIM_API UAtmosphereComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	UAtmosphereComponent();

protected:
	virtual void BeginPlay() override;

public:	
	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class UStaticMeshComponent* Skybox;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class USkyLightComponent* SkyLight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class UDirectionalLightComponent* Sun;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class UDirectionalLightComponent* Moon;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class USkyAtmosphereComponent* SkyAtmosphere;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class UExponentialHeightFogComponent* Fog;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class UCloudComponent* Clouds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Niagara")
		class UNiagaraComponent* WindComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		class UNaturalDisasterComponent* NaturalDisasterComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		float Speed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere")
		FCalendarStruct Calendar;

	UPROPERTY(BlueprintReadOnly, Category = "Wind")
		FRotator WindRotation;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind")
		UMaterialParameterCollection* WindCollection;

	UPROPERTY(BlueprintReadOnly, Category = "Wind")
		int32 WindSpeed;

	UPROPERTY(BlueprintReadOnly, Category = "Wind")
		int32 TargetWindSpeed;

	UPROPERTY()
		class AGrid* Grid;

	UFUNCTION()
		void AlterWind();

	void SetWindDimensions(int32 Size);

	void SetDisplayText(int32 Hour);

	UFUNCTION(BlueprintCallable)
		int32 GetTimeToCompleteDay();

	// Fire
	void SetOnFire(AActor* Actor, int32 Instance = INDEX_NONE, bool bLoad = false);

	UNiagaraComponent* GetFireComponent(AActor* Actor, int32 Instance = INDEX_NONE);

	void ClearFire(AActor* Actor, int32 Instance = INDEX_NONE);

	void CreateWaterComponent(class UNiagaraSystem* WaterSystem, AActor* Actor);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire")
		class UNiagaraSystem* FireSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire")
		class USoundBase* FireSound;

	UPROPERTY()
		TMap<class UNiagaraComponent*, AActor*> WaterComponents;

	// Seasons
	void SetSeasonAffect(FString Period, float Increment);

	UFUNCTION()
		void AlterSeasonAffectGradually(FString Period, float Increment);

	void SetSeasonValues(TArray<float> Values);

	// Lightning
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lightning")
		class UNiagaraSystem* LightningSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lightning")
		class USoundBase* LightningSound;

	void SpawnLightning(FVector StartLocation, FVector EndLocation, bool bFire);

private:
	FCriticalSection SeasonLock;
};
