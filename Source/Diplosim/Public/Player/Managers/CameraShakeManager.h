#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CameraShakeManager.generated.h"

USTRUCT()
struct FCameraShakeStruct
{
	GENERATED_USTRUCT_BODY()

	UPROPERTY()
		FString ID;

	UPROPERTY()
		AActor* Actor;

	UPROPERTY()
		TArray<class UCameraShakeSourceComponent*> Components;

	UPROPERTY()
		bool bClear;

	UPROPERTY()
		bool bFollowLocation;

	UPROPERTY()
		float Time;

	FCameraShakeStruct()
	{
		ID = "";
		Actor = nullptr;
		bClear = false;
		bFollowLocation = false;
		Time = 0.0f;
	}

	bool operator==(const FCameraShakeStruct& other) const
	{
		return (other.ID == ID && other.Actor == Actor);
	}
};

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class DIPLOSIM_API UCameraShakeManager : public UActorComponent
{
	GENERATED_BODY()

public:	
	UCameraShakeManager();

	void CameraShakeLoop(class ACamera* Camera, float DeltaTime);

	void CreateCameraShake(FString ID, AActor* Actor, TSubclassOf<class UCameraShakeBase> CameraShakeClass, FVector Location, bool bFollowLocation, float InnerRadius, float OuterRadius, float Scale = 1.0f, float Time = 0.0f);

	void RemoveCameraShakes(FString ID, AActor* Actor);

	TArray<FCameraShakeStruct> GetCameraShakeSructs(AActor* Actor);

	TDoubleLinkedList<FCameraShakeStruct> CameraShakeComponents;

private:
	FCriticalSection CameraShakeLoopLock;
	FCriticalSection CameraShakeLock;
};
