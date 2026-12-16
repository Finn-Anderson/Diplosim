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

	Async(EAsyncExecution::TaskGraph, [this, Camera, DeltaTime]() {
		FScopeTryLock loopLock(&CameraShakeLoopLock);
		if (!loopLock.IsLocked())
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

				FCameraShakeDuration duration = component->CameraShake->GetDefaultObject<UCameraShakeBase>()->GetCameraShakeDuration();

				if (shake.bClear || (!duration.IsInfinite() && duration.Get() <= shake.Time)) {
					component->StopAllCameraShakes(true);
					Async(EAsyncExecution::TaskGraphMainThread, [component]() { component->DestroyComponent(); });

					shake.Components.RemoveAt(i);

					continue;
				}

				if (shake.bFollowLocation)
					component->SetWorldLocation(Camera->GetTargetActorLocation(shake.Actor));
			}

			shake.Time += DeltaTime;

			if (!shake.Components.IsEmpty())
				continue;

			FScopeLock lock(&CameraShakeLock);
			CameraShakeComponents.RemoveNode(currentNode);
		}
	});
}

void UCameraShakeManager::CreateCameraShake(FString ID, AActor* Actor, TSubclassOf<class UCameraShakeBase> CameraShakeClass, FVector Location, bool bFollowLocation, float InnerRadius, float OuterRadius, float Scale, float Time)
{
	Async(EAsyncExecution::TaskGraphMainThread, [this, ID, Actor, CameraShakeClass, Location, bFollowLocation, InnerRadius, OuterRadius, Scale, Time]() {
		FScopeLock lock(&CameraShakeLock);

		UCameraShakeSourceComponent* component = NewObject<UCameraShakeSourceComponent>(this, UCameraShakeSourceComponent::StaticClass(), *ID);
		component->SetupAttachment(GetOwner()->GetRootComponent());
		component->SetWorldLocation(Location);
		component->RegisterComponent();
		component->StartCameraShake(CameraShakeClass, 1.0f, ECameraShakePlaySpace::World);
		component->CameraShake = CameraShakeClass;
		component->Attenuation = ECameraShakeAttenuation::Quadratic;
		component->InnerAttenuationRadius = InnerRadius * Scale;
		component->OuterAttenuationRadius = FMath::Max(OuterRadius * Scale, 300.0f);

		FCameraShakeStruct cameraShakeStruct;
		cameraShakeStruct.ID = ID + FString::SanitizeFloat(GetWorld()->GetRealTimeSeconds());
		cameraShakeStruct.Actor = Actor;

		auto node = CameraShakeComponents.FindNode(cameraShakeStruct);

		if (node == nullptr) {
			cameraShakeStruct.bFollowLocation = bFollowLocation;
			cameraShakeStruct.Time = Time;
			cameraShakeStruct.Components.Add(component);
			CameraShakeComponents.AddTail(cameraShakeStruct);
		}
		else
			node->GetValue().Components.Add(component);
	});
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

TArray<FCameraShakeStruct> UCameraShakeManager::GetCameraShakeSructs(AActor* Actor)
{
	TArray<FCameraShakeStruct> shakeStructs;

	for (const FCameraShakeStruct shakeStruct : CameraShakeComponents) {
		if (shakeStruct.Actor != Actor || shakeStruct.bClear)
			continue;

		shakeStructs.Add(shakeStruct);
	}

	return shakeStructs;
}