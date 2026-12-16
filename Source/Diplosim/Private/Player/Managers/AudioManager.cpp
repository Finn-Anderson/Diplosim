#include "Player/Managers/AudioManager.h"

#include "NiagaraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Camera/CameraComponent.h"

#include "AI/AI.h"
#include "AI/AIMovementComponent.h"
#include "Map/Grid.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Map/Atmosphere/Clouds.h"
#include "Player/Camera.h"
#include "Player/Components/CameraMovementComponent.h"
#include "Player/Components/SaveGameComponent.h"
#include "Player/Managers/ConquestManager.h"
#include "Universal/DiplosimUserSettings.h"

UAudioManager::UAudioManager()
{
	PrimaryComponentTick.bCanEverTick = false;

	TMap<UAudioComponent**, FName> components;
	components.Add(&InteractAudioComponent, TEXT("InteractAudioComponent"));
	components.Add(&AmbientWindAudioComponent, TEXT("AmbientWindAudioComponent"));
	components.Add(&AmbientTreesAudioComponent, TEXT("AmbientTreesAudioComponent"));
	components.Add(&AmbientSeaAudioComponent, TEXT("AmbientSeaAudioComponent"));
	components.Add(&AmbientRainAudioComponent, TEXT("AmbientRainAudioComponent"));
	components.Add(&AmbientLavaAudioComponent, TEXT("AmbientLavaAudioComponent"));
	components.Add(&AmbientWaterfallAudioComponent, TEXT("AmbientWaterfallAudioComponent"));
	components.Add(&MusicAudioComponent, TEXT("MusicAudioComponent"));

	for (auto element : components) {
		auto component = CreateDefaultSubobject<UAudioComponent>(element.Value);
		*element.Key = component;
		component->SetAutoActivate(false);
		
		if (component == InteractAudioComponent || component == MusicAudioComponent)
			component->SetUISound(true);

		if (component == InteractAudioComponent)
			component->bCanPlayMultipleInstances = true;
		else
			component->SetVolumeMultiplier(0.0f);
	}

	EventSound = InteractSound = nullptr;
	Camera = nullptr;

	LastTransform = FTransform(FQuat::Identity, FVector::Zero());
	Counter = 0;

	WindSpeedPercentage = -1.0f;
}

void UAudioManager::SetupAttachment(USceneComponent* SceneComponent)
{
	InteractAudioComponent->SetupAttachment(SceneComponent);
	AmbientWindAudioComponent->SetupAttachment(SceneComponent);
	AmbientTreesAudioComponent->SetupAttachment(SceneComponent);
	AmbientSeaAudioComponent->SetupAttachment(SceneComponent);
	AmbientRainAudioComponent->SetupAttachment(SceneComponent);
	AmbientLavaAudioComponent->SetupAttachment(SceneComponent);
	AmbientWaterfallAudioComponent->SetupAttachment(SceneComponent);
	MusicAudioComponent->SetupAttachment(SceneComponent);
}

void UAudioManager::AmbientSoundLoop(float DeltaTime)
{
	if (AmbientSoundComponents.IsEmpty()) {
		if (Camera->SaveGameComponent->IsLoading())
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::CameraShake);

		return;
	}

	Async(EAsyncExecution::TaskGraph, [this, DeltaTime]() {
		FScopeTryLock loopLock(&AmbientSoundLoopLock);
		if (!loopLock.IsLocked())
			return;

		if (Camera->SaveGameComponent->IsLoading()) {
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::BuildingDeath);

			return;
		}

		auto nextNode = AmbientSoundComponents.GetHead();
		while (nextNode != nullptr) {
			if (Camera->SaveGameComponent->IsLoading())
				return;

			auto currentNode = nextNode;
			nextNode = currentNode->GetNextNode();

			FAmbientSoundStruct& sound = currentNode->GetValue();
			for (int32 i = sound.Components.Num() - 1; i > -1; i--) {
				UAudioComponent* component = sound.Components[i];

				if (Camera->CustomTimeDilation > 1.0f) {
					component->SetPaused(true);

					continue;
				}
				else if (component->bIsPaused)
					component->SetPaused(false);

				if (sound.bClear || (!component->IsPlaying() && !sound.bLoop)) {
					component->Stop();
					Async(EAsyncExecution::TaskGraphMainThread, [component]() { component->DestroyComponent(); });

					sound.Components.RemoveAt(i);

					continue;
				}

				if (!component->IsPlaying())
					component->Play();

				if (sound.bFollowLocation)
					component->SetWorldLocation(Camera->GetTargetActorLocation(sound.Actor));
			}

			if (Camera->CustomTimeDilation > 1.0f)
				continue;

			sound.Time += DeltaTime;

			if (!sound.Components.IsEmpty())
				continue;

			FScopeLock lock(&AmbientSoundLock);
			AmbientSoundComponents.RemoveNode(currentNode);
		}
		});
}

void UAudioManager::PlayAmbientSound(FString ID, AActor* Actor, USoundBase* Sound, FVector Location, bool bFollowLocation, bool bLoop, float Pitch, float StartTime)
{
	Async(EAsyncExecution::TaskGraphMainThread, [this, ID, Actor, Sound, Location, bFollowLocation, bLoop, Pitch, StartTime]() {
		FScopeLock lock(&AmbientSoundLock);

		UAudioComponent* component = NewObject<UAudioComponent>(this, UAudioComponent::StaticClass(), *ID);
		component->SetupAttachment(GetOwner()->GetRootComponent());
		component->SetWorldLocation(Location);
		component->RegisterComponent();
		component->SetSound(Sound);
		component->SetVolumeMultiplier(Camera->Settings->GetAmbientVolume() * Camera->Settings->GetMasterVolume());
		component->SetPitchMultiplier(Pitch * Camera->Stream.FRandRange(0.9f, 1.1f));
		component->Play(StartTime);

		FAmbientSoundStruct soundStruct;
		soundStruct.ID = ID;
		soundStruct.Actor = Actor;

		auto node = AmbientSoundComponents.FindNode(soundStruct);

		if (node == nullptr) {
			soundStruct.bLoop = bLoop;
			soundStruct.bFollowLocation = bFollowLocation;
			soundStruct.Components.Add(component);
			AmbientSoundComponents.AddTail(soundStruct);
		}
		else
			node->GetValue().Components.Add(component);
	});
}

void UAudioManager::StopAmbientSound(FString ID, AActor* Actor)
{
	FScopeLock lock(&AmbientSoundLock);

	FAmbientSoundStruct soundStruct;
	soundStruct.ID = ID;
	soundStruct.Actor = Actor;

	auto node = AmbientSoundComponents.FindNode(soundStruct);

	if (node == nullptr)
		return;

	node->GetValue().bClear = true;
}

void UAudioManager::StopAmbientSound(AActor* Actor)
{
	FScopeLock lock(&AmbientSoundLock);

	for (FAmbientSoundStruct& soundStruct : AmbientSoundComponents) {
		if (soundStruct.Actor != Actor)
			continue;

		soundStruct.bClear = true;
	}
}

void UAudioManager::SetAmbientSoundVolumes()
{
	FScopeLock lock(&AmbientSoundLock);

	float volume = Camera->Settings->GetAmbientVolume() * Camera->Settings->GetMasterVolume();

	for (const FAmbientSoundStruct soundStruct : AmbientSoundComponents) {
		for (UAudioComponent* component : soundStruct.Components) {
			if (!component)
				continue;

			component->SetVolumeMultiplier(volume);
		}
	}
}

TArray<FAmbientSoundStruct> UAudioManager::GetAmbientSoundSructs(AActor* Actor)
{
	FScopeLock lock(&AmbientSoundLock);

	TArray<FAmbientSoundStruct> soundStructs;

	for (const FAmbientSoundStruct soundStruct : AmbientSoundComponents) {
		if (soundStruct.Actor != Actor || soundStruct.bClear)
			continue;

		soundStructs.Add(soundStruct);
	}

	return soundStructs;
}

void UAudioManager::PlayInteractSound(USoundBase* Sound, float Pitch)
{
	InteractAudioComponent->SetSound(Sound);
	InteractAudioComponent->SetPitchMultiplier(Pitch);
	InteractAudioComponent->SetVolumeMultiplier(Camera->Settings->GetMasterVolume() * Camera->Settings->GetSFXVolume());

	InteractAudioComponent->Play();
}

void UAudioManager::CalculateAmbientEnvironmentSound(bool bForce)
{
	if (!AmbientWindAudioComponent->IsActive())
		AmbientWindAudioComponent->Activate();

	if (!AmbientTreesAudioComponent->IsActive())
		AmbientTreesAudioComponent->Activate();

	if (!AmbientSeaAudioComponent->IsActive())
		AmbientSeaAudioComponent->Activate();

	if (!AmbientRainAudioComponent->IsActive())
		AmbientRainAudioComponent->Activate();

	if (!Camera->Grid->bLava) {
		if (AmbientLavaAudioComponent->IsActive())
			AmbientLavaAudioComponent->Deactivate();
	}
	else if (!AmbientLavaAudioComponent->IsActive())
		AmbientLavaAudioComponent->Activate();

	if (!AmbientWaterfallAudioComponent->IsActive())
		AmbientWaterfallAudioComponent->Activate();

	Async(EAsyncExecution::TaskGraph, [this, bForce]() {
		FScopeTryLock lock(&AmbientLock);
		if (!lock.IsLocked())
			return;

		FTransform transform = Camera->CameraComponent->GetComponentTransform();
		if ((transform.GetLocation() - LastTransform.GetLocation()).IsNearlyZero(1.0f) && !bForce)
			return;

		if (Counter > 0 && !bForce) {
			Counter--;

			return;
		}

		LastTransform = transform;
		Counter = 20;

		float volume = Camera->Settings->GetAmbientVolume() * Camera->Settings->GetMasterVolume();

		// Wind
		AmbientWindAudioComponent->SetVolumeMultiplier((LastTransform.GetLocation().Z / Camera->MovementComponent->MaxLength) * volume * GetWindSpeedVolume());
		
		// Trees
		FVector closestPoint = FVector(100000000000.0f);
		for (const FResourceHISMStruct& treeStruct : Camera->Grid->TreeStruct) {
			if (!treeStruct.Resource->ResourceHISM)
				continue;

			for (int32 i = 0; i < treeStruct.Resource->ResourceHISM->GetInstanceCount(); i++) {
				if (!treeStruct.Resource->ResourceHISM->IsValidInstance(i))
					continue;

				FTransform t;
				treeStruct.Resource->ResourceHISM->GetInstanceTransform(i, t, true);

				if (FVector::Dist(t.GetLocation(), LastTransform.GetLocation()) > FVector::Dist(closestPoint, LastTransform.GetLocation()))
					continue;

				closestPoint = t.GetLocation();
			}
		}

		CalculateAmbientVolume(AmbientTreesAudioComponent, volume * GetWindSpeedVolume(), closestPoint, false);

		// Sea
		closestPoint = FVector(100000000000.0f);
		for (TArray<FTileStruct>& row : Camera->Grid->Storage) {
			for (FTileStruct& tile : row) {
				if (tile.Level != 0)
					continue;

				bool bSeaEdgeTile = tile.AdjacentTiles.Num() < 4;
				if (!bSeaEdgeTile) {
					for (auto& element : tile.AdjacentTiles) {
						if (element.Value->Level > -1)
							continue;

						bSeaEdgeTile = true;
						break;
					}
				}

				if (!bSeaEdgeTile)
					continue;

				FTransform t = Camera->Grid->GetTransform(&tile);

				if (FVector::Dist(t.GetLocation(), LastTransform.GetLocation()) > FVector::Dist(closestPoint, LastTransform.GetLocation()))
					continue;

				closestPoint = t.GetLocation();
			}
		}

		FHitResult hit;
		if (GetWorld()->LineTraceSingleByChannel(hit, LastTransform.GetLocation(), FVector(LastTransform.GetLocation().X, LastTransform.GetLocation().Y, 0.0f), ECC_GameTraceChannel1) && hit.Component == Camera->Grid->SeaComponent && FVector::Dist(hit.Location, LastTransform.GetLocation()) < FVector::Dist(closestPoint, LastTransform.GetLocation()))
			closestPoint = hit.Location;

		CalculateAmbientVolume(AmbientSeaAudioComponent, volume, closestPoint, false);

		// Rain
		closestPoint = FVector(100000000000.0f);
		for (const FCloudStruct& cloudStruct : Camera->Grid->AtmosphereComponent->Clouds->Clouds) {
			if (!cloudStruct.Precipitation)
				continue;

			for (int32 i = 0; i < cloudStruct.HISMCloud->GetInstanceCount(); i++) {
				if (!cloudStruct.HISMCloud->IsValidInstance(i))
					continue;

				FTransform t;
				cloudStruct.HISMCloud->GetInstanceTransform(i, t, true);

				if (FVector::DistXY(t.GetLocation(), LastTransform.GetLocation()) > FVector::DistXY(closestPoint, LastTransform.GetLocation()))
					continue;

				closestPoint = t.GetLocation();
			}
		}

		TArray<UNiagaraComponent*> components;
		Camera->Grid->AtmosphereComponent->WaterComponents.GenerateKeyArray(components);
		for (int32 i = components.Num() - 1; i > -1; i--) {
			UNiagaraComponent* waterComp = components[i];

			if (!waterComp || !waterComp->IsActive()) {
				Camera->Grid->AtmosphereComponent->WaterComponents.Remove(waterComp);
				components.RemoveAt(i);

				continue;
			}

			FVector point;
			waterComp->GetClosestPointOnCollision(LastTransform.GetLocation(), point);

			if (FVector::DistXY(point, LastTransform.GetLocation()) > FVector::DistXY(closestPoint, LastTransform.GetLocation()))
				continue;

			closestPoint = point;
		}

		CalculateAmbientVolume(AmbientRainAudioComponent, volume, closestPoint, true);

		// Lava
		closestPoint = FVector(100000000000.0f);
		for (const FVector& location : Camera->Grid->LavaSpawnLocations) {
			if (FVector::Dist(location, LastTransform.GetLocation()) > FVector::Dist(closestPoint, LastTransform.GetLocation()))
				continue;

			closestPoint = location;
		}

		CalculateAmbientVolume(AmbientLavaAudioComponent, volume, closestPoint, false);

		// Waterfall
		closestPoint = FVector(100000000000.0f);
		for (const FVector& location : Camera->Grid->WaterfallSpawnLocations) {
			if (FVector::Dist(location, LastTransform.GetLocation()) > FVector::Dist(closestPoint, LastTransform.GetLocation()))
				continue;

			closestPoint = location;
		}

		CalculateAmbientVolume(AmbientWaterfallAudioComponent, volume, closestPoint, false);
	});
}

void UAudioManager::AlterWindPitch(float WindSpeedPerc)
{
	bool recalc = WindSpeedPercentage != -1.0f ? true : false;

	WindSpeedPercentage = WindSpeedPerc;

	AmbientWindAudioComponent->SetPitchMultiplier(WindSpeedPercentage);
	AmbientTreesAudioComponent->SetPitchMultiplier(WindSpeedPercentage);

	if (recalc)
		CalculateAmbientEnvironmentSound(true);
}

void UAudioManager::ClearAmbientSound()
{
	AmbientWindAudioComponent->SetVolumeMultiplier(0.0f);
	AmbientTreesAudioComponent->SetVolumeMultiplier(0.0f);
	AmbientSeaAudioComponent->SetVolumeMultiplier(0.0f);
	AmbientRainAudioComponent->SetVolumeMultiplier(0.0f);
	AmbientLavaAudioComponent->SetVolumeMultiplier(0.0f);
	AmbientWaterfallAudioComponent->SetVolumeMultiplier(0.0f);

	FScopeLock lock(&AmbientSoundLock);
	auto nextNode = AmbientSoundComponents.GetHead();
	while (nextNode != nullptr) {
		auto currentNode = nextNode;
		nextNode = currentNode->GetNextNode();

		FAmbientSoundStruct& sound = currentNode->GetValue();
		StopAmbientSound(sound.ID, sound.Actor);
	}
}

void UAudioManager::CalculateAmbientVolume(UAudioComponent* AudioComponent, float Volume, FVector ClosestPoint, bool bIgnoreZ)
{
	float d = 100000000.0f;
	if (bIgnoreZ)
		d = FVector::DistXY(LastTransform.GetLocation(), ClosestPoint);
	else
		d = FVector::Dist(LastTransform.GetLocation(), ClosestPoint);

	float distance = FMath::Min(1.0f / FMath::Pow(FMath::LogX(200, d), 10) * 2.0f, 1.0f);
	AudioComponent->SetVolumeMultiplier(distance * Volume);
}

TArray<USoundBase*> UAudioManager::GetResourceSounds(AResource* Resource)
{
	for (const FCitizenResourceStruct& crs : CitizenResourceStruct) {
		if (!crs.Resources.Contains(Resource->GetClass()))
			continue;

		return crs.Sounds;
	}

	return TArray<USoundBase*>();
}

float UAudioManager::GetWindSpeedVolume()
{
	return WindSpeedPercentage * 1.25f;
}
