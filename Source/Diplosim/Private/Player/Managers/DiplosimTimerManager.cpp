#include "Player/Managers/DiplosimTimerManager.h"

#include "Misc/ScopeTryLock.h"

#include "AI/AI.h"
#include "AI/DiplosimAIController.h"
#include "AI/Citizen/Citizen.h"
#include "AI/Citizen/Components/BioComponent.h"
#include "AI/Citizen/Components/BuildingComponent.h"
#include "AI/Citizen/Components/HappinessComponent.h"
#include "Buildings/Work/Service/Orphanage.h"
#include "Map/Grid.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Map/Atmosphere/Clouds.h"
#include "Map/Atmosphere/NaturalDisasterComponent.h"
#include "Player/Camera.h"
#include "Player/Components/SaveGameComponent.h"
#include "Player/Managers/DiseaseManager.h"
#include "Universal/HealthComponent.h"
#include "Universal/DiplosimGameModeBase.h"

UDiplosimTimerManager::UDiplosimTimerManager()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UDiplosimTimerManager::TimerLoop(ACamera* Camera)
{
	if (Timers.IsEmpty()) {
		if (Camera->SaveGameComponent->IsLoading())
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::Timer);

		return;
	}

	Async(EAsyncExecution::TaskGraph, [this, Camera]() {
		FScopeTryLock loopLock(&TimerLoopLock);
		if (!loopLock.IsLocked())
			return;

		if (Camera->SaveGameComponent->IsLoading()) {
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::Timer);

			return;
		}

		auto nextNode = Timers.GetHead();
		while (nextNode != nullptr) {
			if (Camera->SaveGameComponent->IsLoading())
				return;

			auto currentNode = nextNode;
			nextNode = currentNode->GetNextNode();

			FTimerStruct& timer = currentNode->GetValue();

			if (timer.Actor == nullptr) {
				FScopeLock lock(&TimerLock);
				Timers.RemoveNode(currentNode);

				continue;
			}

			if (timer.bPaused)
				continue;

			double currentTime = Camera->GetWorld()->GetTimeSeconds();

			timer.Timer = FMath::Min(timer.Timer + currentTime - timer.LastUpdateTime, timer.Target);
			timer.LastUpdateTime = currentTime;

			if (timer.Timer >= timer.Target && !timer.bModifying) {
				timer.bModifying = true;

				if (timer.bOnGameThread)
					Async(EAsyncExecution::TaskGraphMainTick, [this, &timer]() { CallTimerFunction(&timer); });
				else
					CallTimerFunction(&timer);
			}

			if (!timer.bDone)
				continue;

			if (timer.bRepeat) {
				timer.Timer = 0;
				timer.bModifying = false;
				timer.bDone = false;
			}
			else {
				FScopeLock lock(&TimerLock);
				Timers.RemoveNode(currentNode);
			}
		}
	});
}

void UDiplosimTimerManager::CreateTimer(FString Identifier, AActor* Actor, float Time, FName FunctionName, TArray<FTimerParameterStruct> Params, bool Repeat, bool OnGameThread)
{
	FTimerStruct* t = FindTimer(Identifier, Actor);
	if (t != nullptr && t->Target > t->Timer)
		return;

	FScopeLock lock(&TimerLock);

	FTimerStruct timer;
	timer.CreateTimer(Identifier, Actor, Time, FunctionName, Params, Repeat, OnGameThread);
	timer.LastUpdateTime = Actor->GetWorld()->GetTimeSeconds();

	Timers.AddTail(timer);
}

FTimerStruct* UDiplosimTimerManager::FindTimer(FString ID, AActor* Actor)
{
	FScopeLock lock(&TimerLock);

	if (Actor == nullptr)
		return nullptr;

	FTimerStruct timer;
	timer.ID = ID;
	timer.Actor = Actor;

	auto node = Timers.FindNode(timer);

	if (node == nullptr)
		return nullptr;

	return &node->GetValue();
}

void UDiplosimTimerManager::RemoveTimer(FString ID, AActor* Actor)
{
	FTimerStruct* timer = FindTimer(ID, Actor);

	if (timer == nullptr)
		return;

	timer->Actor = nullptr;
}

void UDiplosimTimerManager::RemoveAllTimers(AActor* Actor, TArray<FString> Exceptions)
{
	FScopeLock lock(&TimerLock);

	for (FTimerStruct& timer : Timers) {
		if (timer.Actor != Actor || Exceptions.Contains(timer.ID))
			continue;

		timer.Actor = nullptr;
	}
}

void UDiplosimTimerManager::ResetTimer(FString ID, AActor* Actor)
{
	FTimerStruct* timer = FindTimer(ID, Actor);

	if (timer == nullptr)
		return;

	timer->Timer = 0;
}

void UDiplosimTimerManager::PauseTimer(FString ID, AActor* Actor, bool bPause)
{
	FTimerStruct* timer = FindTimer(ID, Actor);

	if (timer == nullptr)
		return;

	timer->bPaused = bPause;
}

void UDiplosimTimerManager::UpdateTimerLength(FString ID, AActor* Actor, int32 NewTarget)
{
	FTimerStruct* timer = FindTimer(ID, Actor);

	if (timer == nullptr)
		return;

	timer->Target = NewTarget;
}

float UDiplosimTimerManager::GetElapsedTime(FString ID, AActor* Actor)
{
	FTimerStruct* timer = FindTimer(ID, Actor);

	if (timer == nullptr)
		return 0.0f;

	return timer->Target - timer->Timer;
}

float UDiplosimTimerManager::GetElapsedPercentage(FString ID, AActor* Actor)
{
	FTimerStruct* timer = FindTimer(ID, Actor);

	if (timer == nullptr)
		return 0.0f;

	return (timer->Target - timer->Timer) / timer->Target;
}

bool UDiplosimTimerManager::DoesTimerExist(FString ID, AActor* Actor)
{
	FTimerStruct* timer = FindTimer(ID, Actor);

	if (timer == nullptr)
		return false;

	return true;
}

#define SET_OBJECT(object) \
	function = object->FindFunction(Timer->FuncName); \
	if (function != nullptr) \
		return TTuple<UObject*, UFunction*>(object, function);

TTuple<UObject*, UFunction*> UDiplosimTimerManager::GetFunction(FTimerStruct* Timer)
{
	UFunction* function = nullptr;

	SET_OBJECT(Timer->Actor);

	for (UActorComponent* component : Timer->Actor->GetComponents()) {
		SET_OBJECT(component);
	}

	for (TObjectPtr<AActor> child : Timer->Actor->Children) {
		if (!IsValid(child))
			continue;

		SET_OBJECT(child);
	}

	UE_LOGFMT(LogTemp, Fatal, "Function '{name}' not found with '{actor}'", Timer->FuncName.ToString(), Timer->Actor->GetName());
}

#define SET_TYPE(type_) \
	if (type == #type_) \
		*functionProperty->ContainerPtrToValuePtr<type_>(buffer) = GetParameter<type_>(Timer, count);

void UDiplosimTimerManager::CallTimerFunction(FTimerStruct* Timer)
{
	if (Timer == nullptr || Timer->Actor == nullptr)
		return;

	TTuple<UObject*, UFunction*> objFunc = GetFunction(Timer);

	int32 count = 0;

	uint8* buffer = (uint8*)FMemory_Alloca(objFunc.Value->ParmsSize);
	FMemory::Memzero(buffer, objFunc.Value->ParmsSize);

	for (TFieldIterator<FProperty> it(objFunc.Value); it && it->HasAnyPropertyFlags(CPF_Parm); ++it) {
		FProperty* functionProperty = *it;
		FString type = functionProperty->GetCPPType();

		if (Timer->Parameters.Num() > count) {
			// Actors
			SET_TYPE(AActor*); 
			SET_TYPE(ACamera*);
			SET_TYPE(ABuilding*);
			SET_TYPE(ACitizen*);
			SET_TYPE(AResource*);

			// Objects
			SET_TYPE(USoundBase*);
			SET_TYPE(UPrimitiveComponent*);

			// Rest
			SET_TYPE(FVector);
			SET_TYPE(TArray<FVector>);
			SET_TYPE(FLinearColor);
			SET_TYPE(bool);
			SET_TYPE(FFactionStruct);
			SET_TYPE(int32);
			SET_TYPE(float);
			SET_TYPE(FString);
			SET_TYPE(FGuid);
			SET_TYPE(FLawStruct);
			SET_TYPE(TSubclassOf<AResource>);
			SET_TYPE(EAttendStatus);
			SET_TYPE(EEnemyTypes);
		}

		count++;
	}

	FFrame stack(objFunc.Key, objFunc.Value, buffer, NULL, objFunc.Value->ChildProperties);

	const bool bHasReturnParam = objFunc.Value->ReturnValueOffset != MAX_uint16;
	uint8* ReturnValueAddress = bHasReturnParam ? (buffer + objFunc.Value->ReturnValueOffset) : nullptr;

	objFunc.Value->Invoke(objFunc.Key, stack, ReturnValueAddress);

	Timer->bDone = true;
}