#include "Player/Managers/CameraShakeManager.h"

#include "Camera/CameraShakeSourceComponent.h"

#include "Player/Camera.h"
#include "Player/Components/SaveGameComponent.h"

UCameraShakeManager::UCameraShakeManager()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UCameraShakeManager::CameraShakeLoop(ACamera* Camera, float DeltaTime)
{
	if (CameraShakeComponents.IsEmpty()) {
		if (Camera->SaveGameComponent->IsLoading())
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::CameraShake);

		return;
	}

	Async(EAsyncExecution::TaskGraph, [this, Camera]() {
		FScopeTryLock lock(&CameraShakeLoopLock);
		if (!lock.IsLocked())
			return;

		if (Camera->SaveGameComponent->IsLoading()) {
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::BuildingDeath);

			return;
		}

		auto nextNode = CameraShakeComponents.GetHead();
		while (nextNode != nullptr) {
			if (Camera->SaveGameComponent->IsLoading())
				return;

			auto currentNode = nextNode;
			nextNode = currentNode->GetNextNode();

			FCameraShakeStruct& shake = currentNode->GetValue();
			for (int32 i = shake.Components.Num() - 1; i > -1; i--) {
				UCameraShakeSourceComponent* component = shake.Components[i];

				if (shake.bClear) {
					component->StopAllCameraShakes(true);
					component->DestroyComponent();

					shake.Components.RemoveAt(i);

					continue;
				}

				FVector location = Camera->GetTargetActorLocation(shake.Actor);
				if (location != FVector::Zero())
					component->SetWorldLocation(location);
			}

			if (!shake.Components.IsEmpty())
				continue;

			FScopeLock lock(&CameraShakeLock);
			CameraShakeComponents.RemoveNode(currentNode);
		}
	});
}

void UCameraShakeManager::CreateCameraShake(FString ID, AActor* Actor, TSubclassOf<class UCameraShakeBase> CameraShakeClass, FVector Location)
{
	FScopeLock lock(&CameraShakeLock);

	UCameraShakeSourceComponent* component = NewObject<UCameraShakeSourceComponent>(this, UCameraShakeSourceComponent::StaticClass());
	component->SetupAttachment(GetOwner()->GetRootComponent());
	component->SetWorldLocation(Location);
	component->RegisterComponent();
	component->StartCameraShake(CameraShakeClass);

	FCameraShakeStruct cameraShakeStruct;
	cameraShakeStruct.ID = ID;
	cameraShakeStruct.Actor = Actor;

	auto node = CameraShakeComponents.FindNode(cameraShakeStruct);

	if (node == nullptr) {
		cameraShakeStruct.Components.Add(component);
		CameraShakeComponents.AddTail(cameraShakeStruct);
	}
	else
		node->GetValue().Components.Add(component);
}

void UCameraShakeManager::RemoveCameraShakes(FString ID, AActor* Actor)
{
	FScopeLock lock(&CameraShakeLock);

	FCameraShakeStruct cameraShakeStruct;
	cameraShakeStruct.ID = ID;
	cameraShakeStruct.Actor = Actor;

	auto node = CameraShakeComponents.FindNode(cameraShakeStruct);

	if (node == nullptr)
		return;

	node->GetValue().bClear = true;
}

TArray<TSubclassOf<class UCameraShakeBase>> UCameraShakeManager::GetCameraShakeClasses(FString ID, AActor* Actor)
{
	FScopeLock lock(&CameraShakeLock);

	FCameraShakeStruct cameraShakeStruct;
	cameraShakeStruct.ID = ID;
	cameraShakeStruct.Actor = Actor;

	auto node = CameraShakeComponents.FindNode(cameraShakeStruct);

	TArray<TSubclassOf<class UCameraShakeBase>> shakeClasses = {};
	if (node != nullptr)
		for (UCameraShakeSourceComponent* component : node->GetValue().Components)
			shakeClasses.Add(component->CameraShake);

	return shakeClasses;
}

TArray<FCameraShakeStruct> UCameraShakeManager::GetCameraShakeSructs(AActor* Actor)
{
	TArray<FCameraShakeStruct> shakeStructs;

	for (const FCameraShakeStruct shakeStruct : CameraShakeComponents) {
		if (shakeStruct.Actor != Actor)
			continue;

		shakeStructs.Add(shakeStruct);
	}

	return shakeStructs;
}
