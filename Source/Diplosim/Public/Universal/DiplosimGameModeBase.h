#pragma once

#include "CoreMinimal.h"
#include "Universal/DiplosimUniversalTypes.h"
#include "GameFramework/GameModeBase.h"
#include "DiplosimGameModeBase.generated.h"

USTRUCT(BlueprintType)
struct FEnemiesStruct
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		TArray<TSubclassOf<class AResource>> Resources;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		int32 Tally;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		int32 Weight;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		FLinearColor Colour;

	FEnemiesStruct()
	{
		Tally = 0;
		Weight = 1;
		Colour = FLinearColor(1.0f, 1.0f, 1.0f);
	}
};

USTRUCT(BlueprintType)
struct FDiedToStruct
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY()
		TWeakObjectPtr<AActor> Actor;

	UPROPERTY()
		int32 Kills;

	FDiedToStruct()
	{
		Actor = nullptr;
		Kills = 0;
	}

	bool operator==(const FDiedToStruct& other) const
	{
		return (other.Actor == Actor);
	}
};

USTRUCT(BlueprintType)
struct FWaveStruct
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY()
		TArray<FVector> SpawnLocations;

	UPROPERTY()
		TArray<FDiedToStruct> DiedTo;

	UPROPERTY()
		TArray<TWeakObjectPtr<AActor>> Threats;

	UPROPERTY()
		int32 NumKilled;

	FWaveStruct()
	{
		SpawnLocations = {};
		DiedTo = {};
		Threats = {};
		NumKilled = 0;
	}

	void SetDiedTo(AActor* Attacker)
	{
		FDiedToStruct diedTo;
		diedTo.Actor = Attacker;
		diedTo.Kills = 1;

		if (DiedTo.Contains(diedTo)) {
			int32 index;
			DiedTo.Find(diedTo, index);

			DiedTo[index].Kills++;
		}
		else {
			DiedTo.Add(diedTo);
		}
	}

	bool operator==(const FWaveStruct& other) const
	{
		return (other.SpawnLocations == SpawnLocations && other.DiedTo == DiedTo && other.NumKilled == NumKilled);
	}
};

USTRUCT()
struct FEnemies
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY()
		EEnemyTypes EnemyType;

	UPROPERTY()
		TArray<class AAI*> Enemies;

	FEnemies()
	{
		EnemyType = EEnemyTypes::Wisp;
	}

	bool operator==(const FEnemies& other) const
	{
		return (other.EnemyType == EnemyType);
	}
};

UCLASS()
class DIPLOSIM_API ADiplosimGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADiplosimGameModeBase();

protected:
	void BeginPlay() override;

public:
	void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable)
		bool IsSnakeFaction(AActor* Actor);

	UFUNCTION(BlueprintCallable)
		bool IsEnemy(AActor* Actor);

	TTuple<bool, int32> DoesEnemiesContainAI(class AAI* AI);

	TArray<class AAI*> GetEnemiesWithType(EEnemyTypes Type);

	int32 GetEnemiesAmount();

	UFUNCTION()
		void SpawnAllEnemies();

	UFUNCTION()
		void StartRaid();

	UFUNCTION()
		void ShowRaidCrystal(bool bShow, FVector Location);

	UFUNCTION()
		void SpawnAtValidLocation(FLinearColor Colour, EEnemyTypes EnemyType);

	bool bEnemiesAllDead();

	bool CheckEnemiesStatus();

	void TallyEnemyData(TSubclassOf<class AResource> Resource, int32 Amount);

	void SetWaveTimer();

	void CheckWaveTimer();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		TSubclassOf<class AEnemy> WispClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		TSubclassOf<class AEnemy> BlessedCrystalClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		TSubclassOf<class AEnemy> ChosenWispClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack")
		TSubclassOf<class UNavAreaBase> NavAreaThreat;

	UPROPERTY()
		TArray<FEnemies> Enemies;

	UPROPERTY()
		TArray<class AAI*> Snakes;

	UPROPERTY()
		TArray<class AAISpawner*> SnakeSpawners;

	UPROPERTY()
		FTimerHandle WaveTimer;

	UPROPERTY()
		TArray<FWaveStruct> WavesData;

	UPROPERTY()
		class AGrid* Grid;

	UPROPERTY()
		class ACamera* Camera;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
		TArray<FEnemiesStruct> EnemiesData;

	UPROPERTY()
		float TargetOpacity;

	UPROPERTY()
		bool bNoDefensiveBuildings;

private:
	void EvaluateThreats();

	bool PathToBuilding(FVector Location, class UNavigationSystemV1* Nav, const class ANavigationData* NavData);

	TArray<FVector> GetSpawnPoints();

	TArray<FVector> PickSpawnPoints();

	TArray<FVector> GetValidLocations(class UHierarchicalInstancedStaticMeshComponent* HISMComponent, TArray<int32> Instances, TArray<FVector> ValidTiles);

	void SetRaidInformation();

	FCriticalSection WaveLock;
};
