#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AudioManager.generated.h"

USTRUCT(BlueprintType)
struct FCitizenResourceStruct
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sounds")
		TArray<class USoundBase*> Sounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sounds")
		TArray<TSubclassOf<class AResource>> Resources;

	FCitizenResourceStruct()
	{

	}
};

USTRUCT()
struct FAmbientSoundStruct
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY()
		FString ID;

	UPROPERTY()
		AActor* Actor;

	UPROPERTY()
		TArray<class UAudioComponent*> Components;

	UPROPERTY()
		bool bClear;

	UPROPERTY()
		bool bFollowLocation;

	UPROPERTY()
		bool bLoop;

	UPROPERTY()
		float Time;

	FAmbientSoundStruct()
	{
		ID = "";
		Actor = nullptr;
		bClear = false;
		bFollowLocation = false;
		bLoop = false;
		Time = 0.0f;
	}

	bool operator==(const FAmbientSoundStruct& other) const
	{
		return (other.ID == ID && other.Actor == Actor);
	}
};

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class DIPLOSIM_API UAudioManager : public UActorComponent
{
	GENERATED_BODY()

public:	
	UAudioManager();

	void SetupAttachment(class USceneComponent* SceneComponent);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* InteractAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* AmbientWindAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* AmbientTreesAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* AmbientSeaAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* AmbientRainAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* AmbientLavaAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* AmbientWaterfallAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class UAudioComponent* MusicAudioComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class USoundBase* InteractSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		class USoundBase* EventSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		TArray<FCitizenResourceStruct> CitizenResourceStruct;

	UPROPERTY()
		class ACamera* Camera;

	TDoubleLinkedList<FAmbientSoundStruct> AmbientSoundComponents;

	void AmbientSoundLoop(float DeltaTime);

	void PlayAmbientSound(FString ID, AActor* Actor, class USoundBase* Sound, FVector Location, bool bFollowLocation, bool bLoop = false, float Pitch = 1.0f, float StartTime = 0.0f);

	void StopAmbientSound(FString ID, AActor* Actor);

	void StopAmbientSound(AActor* Actor);

	void SetAmbientSoundVolumes();

	TArray<FAmbientSoundStruct> GetAmbientSoundSructs(AActor* Actor);

	void PlayInteractSound(class USoundBase* Sound, float Pitch = 1.0f);

	void CalculateAmbientEnvironmentSound(bool bForce = false);

	void AlterWindPitch(float WindSpeedPerc);

	void ClearAmbientSound();

	void CalculateAmbientVolume(class UAudioComponent* AudioComponent, float Volume, FVector ClosestPoint, bool bIgnoreZ);

	TArray<class USoundBase*> GetResourceSounds(class AResource* Resource);

private:
	FCriticalSection AmbientSoundLoopLock;
	FCriticalSection AmbientSoundLock;

	FCriticalSection AmbientLock;
	int32 Counter;

	FTransform LastTransform;

	float WindSpeedPercentage;

	float GetWindSpeedVolume();
};
