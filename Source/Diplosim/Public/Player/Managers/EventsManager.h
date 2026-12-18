#pragma once

#include "CoreMinimal.h"
#include "Universal/DiplosimUniversalTypes.h"
#include "Components/ActorComponent.h"
#include "EventsManager.generated.h"

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class DIPLOSIM_API UEventsManager : public UActorComponent
{
	GENERATED_BODY()

public:	
	UEventsManager();

	UFUNCTION(BlueprintCallable)
		void CreateEvent(FString FactionName, EEventType Type, TSubclassOf<class ABuilding> Building, class ABuilding* Venue, FString Period, int32 Day, TArray<int32> Hours, bool bRecurring, TArray<ACitizen*> Whitelist, bool bFireFestival = false);

	void SortEvents(FFactionStruct* Faction);

	void ExecuteEvent(FString Period, int32 Day, int32 Hour);

	bool IsEventAtDate(FFactionStruct* Faction, FEventStruct Date, ABuilding* Venue = nullptr);

	bool IsOnEventWhitelist(FFactionStruct* Faction, ACitizen* Citizen);

	UFUNCTION(BlueprintCallable)
		bool IsAttendingEvent(class ACitizen* Citizen);

	bool IsHoliday(class ACitizen* Citizen);

	bool IsProtest(class ACitizen* Citizen);

	FVector GetProtestLocation(class ACitizen* Citizen);

	void RemoveFromEvent(class ACitizen* Citizen);

	UFUNCTION(BlueprintCallable)
		void RemoveEvent(FString FactionName, int32 Index);

	UFUNCTION(BlueprintCallable)
		TArray<FEventStruct> GetAllFactionEvents(FString FactionName);

	TMap<FFactionStruct*, TArray<FEventStruct*>> OngoingEvents();

	void GotoEvent(ACitizen* Citizen, FEventStruct* Event, FFactionStruct* Faction = nullptr);

	bool UpcomingProtest(FFactionStruct* Faction);

	void CreateWedding(int32 Hour);

	void ActivateWeddingSystem(class ABuilding* Building);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Event")
		TArray<FEventStruct> InitEvents;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		TArray<class USoundBase*> MassSounds;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
		TArray<class USoundBase*> MassSoundsFox;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Event")
		class UNiagaraSystem* WeddingSystem;

	UPROPERTY()
		class ACamera* Camera;

private:
	void StartEvent(FFactionStruct* Faction, FEventStruct* Event, int32 Hour);

	void EndEvent(FFactionStruct* Faction, FEventStruct* Event, int32 Hour, bool bAffectUI = true);
};
