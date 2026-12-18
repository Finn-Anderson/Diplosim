#include "Player/Managers/EventsManager.h"

#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NiagaraComponent.h"

#include "AI/AIMovementComponent.h"
#include "AI/DiplosimAIController.h"
#include "AI/Citizen/Citizen.h"
#include "AI/Citizen/Components/BuildingComponent.h"
#include "AI/Citizen/Components/HappinessComponent.h"
#include "AI/Citizen/Components/BioComponent.h"
#include "Buildings/Building.h"
#include "Buildings/Work/Work.h"
#include "Buildings/Work/Booster.h"
#include "Buildings/Misc/Festival.h"
#include "Map/Grid.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Player/Managers/ArmyManager.h"
#include "Player/Managers/CitizenManager.h"
#include "Player/Managers/PoliticsManager.h"

UEventsManager::UEventsManager()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UEventsManager::CreateEvent(FString FactionName, EEventType Type, TSubclassOf<class ABuilding> Building, class ABuilding* Venue, FString Period, int32 Day, TArray<int32> Hours, bool bRecurring, TArray<ACitizen*> Whitelist, bool bFireFestival)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	FEventStruct event;
	event.Type = Type;
	event.Venue = Venue;
	event.Period = Period;
	event.Day = Day;
	event.Hours = Hours;
	event.bRecurring = bRecurring;
	event.bFireFestival = bFireFestival;
	event.Building = Building;
	event.Whitelist = Whitelist;

	if (event.Type == EEventType::Protest) {
		if (faction->Buildings.IsEmpty())
			return;

		ABuilding* building = faction->Buildings[Camera->Stream.RandRange(0, faction->Buildings.Num() - 1)];

		UNavigationSystemV1* nav = UNavigationSystemV1::GetNavigationSystem(GetWorld());
		const ANavigationData* navData = nav->GetDefaultNavDataInstance();

		FNavLocation location;
		nav->GetRandomPointInNavigableRadius(building->GetActorLocation(), 400, location);

		event.Location = location;
	}

	faction->Events.Add(event);
	SortEvents(faction);

	if (IsInGameThread())
		Camera->UpdateEventInfoDisplay();
	else
		Async(EAsyncExecution::TaskGraphMainTick, [this]() { Camera->UpdateEventInfoDisplay(); });
}

void UEventsManager::SortEvents(FFactionStruct* Faction)
{
	TArray<FEventStruct> events;
	FCalendarStruct calendar = Camera->Grid->AtmosphereComponent->Calendar;
	TArray<FString> periods = { "Spring", "Summer", "Autumn", "Winter" };
	int32 calendarNum = calendar.Days[calendar.Index] * 100 + calendar.Hour;

	for (FEventStruct event : Faction->Events) {
		int32 index = 0;

		int32 eventNum = (periods.Find(event.Period) + event.Day) * 100 + event.Hours[0];
		int32 eventDiff = eventNum - calendarNum;

		for (FEventStruct e : events) {
			int32 eNum = (periods.Find(e.Period) + e.Day) * 100 + e.Hours[0];
			int32 eDiff = eNum - calendarNum;

			if ((eventDiff >= 0 && (eDiff < 0 || eDiff > eventDiff)) || (eventDiff < 0 && eDiff < 0 && eventDiff < eDiff))
				break;

			index++;
		}

		events.Insert(event, index);
	}

	Faction->Events = events;
}

void UEventsManager::ExecuteEvent(FString Period, int32 Day, int32 Hour)
{
	Async(EAsyncExecution::TaskGraph, [this, Period, Day, Hour]() {
		for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
			for (int32 i = faction.Events.Num() - 1; i > -1; i--) {
				FEventStruct& event = faction.Events[i];
				FString command = "";

				if (event.Period == Period && event.Day == Day && event.Hours.Contains(Hour)) {
					if (!event.bStarted)
						command = "start";
				}
				else if (event.bStarted)
					command = "end";

				if (command == "")
					continue;

				if (command == "start")
					StartEvent(&faction, &event, Hour);
				else
					EndEvent(&faction, &event, Hour);

				Async(EAsyncExecution::TaskGraphMainThread, [this]() { Camera->UpdateEventInfoDisplay(); });
			}
		}
	});
}

bool UEventsManager::IsEventAtDate(FFactionStruct* Faction, FEventStruct Date, ABuilding* Venue)
{
	for (FEventStruct& event : Faction->Events) {
		if (Date.Period != event.Period || Date.Day != event.Day)
			continue;

		for (int32 hour : Date.Hours) {
			if (!event.Hours.Contains(hour) || Date.Type != event.Type || (Venue != nullptr && Venue != event.Venue && !Venue->IsA(event.Building)))
				continue;

			return false;
		}
	}

	return true;
}

bool UEventsManager::IsOnEventWhitelist(FFactionStruct* Faction, ACitizen* Citizen)
{
	for (FEventStruct& event : Faction->Events) {
		if (!event.Whitelist.Contains(Citizen))
			continue;

		return true;
	}

	return false;
}

bool UEventsManager::IsAttendingEvent(ACitizen* Citizen)
{
	if (Camera->ArmyManager->IsCitizenInAnArmy(Citizen))
		return true;

	for (auto& element : OngoingEvents())
		for (FEventStruct* event : element.Value)
			if (event->Attendees.Contains(Citizen))
				return true;

	return false;
}

bool UEventsManager::IsHoliday(ACitizen* Citizen)
{
	for (auto& element : OngoingEvents())
		for (FEventStruct* event : element.Value)
			if (event->Type == EEventType::Holiday || event->Type == EEventType::Festival)
				return true;

	return false;
}

bool UEventsManager::IsProtest(ACitizen* Citizen) 
{
	for (auto& element : OngoingEvents())
		for (FEventStruct* event : element.Value)
			if (event->Attendees.Contains(Citizen) && event->Type == EEventType::Protest)
				return true;

	return false;
}

FVector UEventsManager::GetProtestLocation(ACitizen* Citizen)
{
	for (auto& element : OngoingEvents())
		for (FEventStruct* event : element.Value)
			if (event->Attendees.Contains(Citizen) && event->Type == EEventType::Protest)
				return event->Location;

	return FVector::Zero();
}

void UEventsManager::RemoveFromEvent(ACitizen* Citizen)
{
	for (auto& element : OngoingEvents()) {
		for (FEventStruct* event : element.Value) {
			if (!event->Attendees.Contains(Citizen))
				continue;

			event->Attendees.Remove(Citizen);

			return;
		}
	}
}

void UEventsManager::RemoveEvent(FString FactionName, int32 Index)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);
	FEventStruct* event = &faction->Events[Index];

	if (event->bStarted)
		EndEvent(faction, event, Camera->Grid->AtmosphereComponent->Calendar.Hour, false);

	faction->Events.RemoveAt(Index);

	Camera->UpdateEventInfoDisplay();
}

TArray<FEventStruct> UEventsManager::GetAllFactionEvents(FString FactionName)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);
	return faction->Events;
}

TMap<FFactionStruct*, TArray<FEventStruct*>> UEventsManager::OngoingEvents()
{
	TMap<FFactionStruct*, TArray<FEventStruct*>> factionEvents;

	for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
		for (FEventStruct& event : faction.Events) {
			if (!event.bStarted)
				continue;

			if (factionEvents.Contains(&faction)) {
				TArray<FEventStruct*>* events = factionEvents.Find(&faction);
				events->Add(&event);
			}
			else
				factionEvents.Add(&faction, { &event });
		}
	}

	return factionEvents;
}

void UEventsManager::GotoEvent(ACitizen* Citizen, FEventStruct* Event, FFactionStruct* Faction)
{
	if (IsAttendingEvent(Citizen) || Citizen->bSleep || (Event->Type != EEventType::Protest && IsValid(Citizen->BuildingComponent->Employment) && (Citizen->BuildingComponent->Employment->bEmergency || (!Citizen->BuildingComponent->Employment->bCanAttendEvents && Citizen->BuildingComponent->Employment->IsWorking(Citizen)))))
		return;

	TArray<AActor*> actors;

	if (IsValid(Event->Venue))
		actors.Add(Event->Venue);
	else if (IsValid(Event->Building)) {
		if (Faction == nullptr)
			Faction = Camera->ConquestManager->GetFaction("", Citizen);

		for (ABuilding* building : Faction->Buildings) {
			if (!building->IsA(Event->Building) || (Event->Type == EEventType::Festival && !Cast<AFestival>(building)->CanHostFestival()) || (Event->Type == EEventType::Mass && building->GetOccupied().IsEmpty()))
				continue;

			actors.Add(building);
		}
	}

	if (Event->Type == EEventType::Protest) {
		if (Citizen->HappinessComponent->GetHappiness() >= 35)
			return;

		Event->Attendees.Add(Citizen);

		Citizen->AIController->DefaultAction();

		return;
	}
	else if (Event->Type == EEventType::Mass) {
		if (IsValid(Citizen->BuildingComponent->Employment) && Citizen->BuildingComponent->Employment->IsA(Event->Building)) {
			if (Citizen->BuildingComponent->BuildingAt != Citizen->BuildingComponent->Employment)
				Citizen->AIController->AIMoveTo(Citizen->BuildingComponent->Employment);

			Event->Attendees.Add(Citizen);

			return;
		}

		if (actors.IsEmpty())
			return;

		ABooster* church = Cast<ABooster>(actors[0]);

		bool validReligion = church->DoesPromoteFavouringValues(Citizen);

		if (Citizen->BioComponent->Age < 18 && (Citizen->BioComponent->Mother != nullptr && church->DoesPromoteFavouringValues(Citizen->BioComponent->Mother.Get()) || Citizen->BioComponent->Father != nullptr && church->DoesPromoteFavouringValues(Citizen->BioComponent->Father.Get())))
			validReligion = true;

		if (!validReligion)
			return;
	}

	ABuilding* chosenBuilding = nullptr;
	ACitizen* chosenOccupant = nullptr;

	for (AActor* actor : actors) {
		ABuilding* building = Cast<ABuilding>(actor);
		ACitizen* occupant = nullptr;

		if (!Citizen->AIController->CanMoveTo(Citizen->AIController->GetActualLocation(building)))
			continue;

		bool bSpace = false;

		for (FCapacityStruct capacity : building->Occupied) {
			if ((!IsValid(capacity.Citizen) && building->GetCapacity() > 0) || capacity.Visitors.Num() == building->Space)
				continue;

			occupant = capacity.Citizen;
			bSpace = true;

			break;
		}

		if (!bSpace)
			continue;

		if (chosenBuilding == nullptr) {
			chosenBuilding = building;
			chosenOccupant = occupant;

			continue;
		}

		double magnitude = Citizen->AIController->GetClosestActor(400.0f, Camera->GetTargetActorLocation(Citizen), chosenBuilding->GetActorLocation(), building->GetActorLocation());

		if (magnitude <= 0.0f)
			continue;

		chosenBuilding = building;
		chosenOccupant = occupant;
	}

	if (chosenBuilding != nullptr) {
		Event->Attendees.Add(Citizen);

		chosenBuilding->AddVisitor(chosenOccupant, Citizen);

		Citizen->AIController->AIMoveTo(chosenBuilding);
	}
}

void UEventsManager::StartEvent(FFactionStruct* Faction, FEventStruct* Event, int32 Hour)
{
	if (Event->Building == nullptr && Event->Venue == nullptr) {
		Faction->Events.RemoveSingle(*Event);

		return;
	}

	Event->bStarted = true;

	if (Event->Type != EEventType::Protest) {
		for (ABuilding* building : Faction->Buildings) {
			if (building->IsA<AWork>())
				Cast<AWork>(building)->CheckWorkStatus(Hour);
			else if (building->IsA<AFestival>() && Event->Type == EEventType::Festival)
				Cast<AFestival>(building)->StartFestival(Event->bFireFestival);
		}
	}

	TArray<ACitizen*> citizens = Faction->Citizens;
	if (!Event->Whitelist.IsEmpty())
		citizens = Event->Whitelist;

	for (ACitizen* citizen : citizens)
		GotoEvent(citizen, Event, Faction);

	if (Event->Type == EEventType::Protest && Camera->PoliticsManager->GetLawValue(Faction->Name, "Protest Length") > 0) {
		FPoliceReport report;
		report.Type = EReportType::Protest;
		report.Wanted.Append(Event->Attendees);

		Faction->Police.PoliceReports.Add(report);
	}
	else if (Event->Type == EEventType::Mass) {
		for (ABuilding* building : Faction->Buildings) {
			if (!building->IsA(Event->Building) || building->GetOccupied().IsEmpty())
				continue;

			ABooster* religiousBuilding = Cast<ABooster>(building);
			TArray<FString> values;
			religiousBuilding->BuildingsToBoost.GenerateValueArray(values);

			USoundBase* sound = nullptr;
			if (values[0] == "Fox")
				sound = MassSoundsFox[0, Camera->Stream.RandRange(0, MassSoundsFox.Num() - 1)];
			else {
				int32 hour = Camera->Grid->AtmosphereComponent->Calendar.Hour;
				if (hour >= 12)
					hour -= 12;

				sound = MassSounds[hour];
			}

			Camera->AudioManager->PlayAmbientSound("Mass", building, sound, building->GetActorLocation(), true);
		}
	}
	else if (Event->Type == EEventType::Marriage)
		ActivateWeddingSystem(Event->Venue);

	Async(EAsyncExecution::TaskGraphMainThread, [this, Event]() { Camera->ShowEvent("Event", EnumToString<EEventType>(Event->Type)); });
}

void UEventsManager::EndEvent(FFactionStruct* Faction, FEventStruct* Event, int32 Hour, bool bAffectUI)
{
	Event->Attendees.Empty();
	Event->bStarted = false;

	if (Event->Type == EEventType::Festival) {
		for (ABuilding* building : Faction->Buildings)
			if (building->IsA<AFestival>())
				Cast<AFestival>(building)->StopFestival();
	}
	else if (Event->Type == EEventType::Marriage)
		Event->Venue->ParticleComponent->Deactivate();

	for (ACitizen* citizen : Faction->Citizens) {
		if (Event->Type == EEventType::Festival) {
			if (IsValid(citizen->BuildingComponent->BuildingAt) && citizen->BuildingComponent->BuildingAt->IsA(Event->Building))
				citizen->HappinessComponent->SetAttendStatus(EAttendStatus::Attended, false);
			else
				citizen->HappinessComponent->SetAttendStatus(EAttendStatus::Missed, false);
		}
		else if (Event->Type == EEventType::Mass) {
			ABooster* church = Cast<ABooster>(Event->Building->GetDefaultObject());

			TArray<FString> faiths;
			church->BuildingsToBoost.GenerateValueArray(faiths);

			if (faiths[0] != citizen->Spirituality.Faith)
				continue;

			if (citizen->bWorshipping)
				citizen->HappinessComponent->SetAttendStatus(EAttendStatus::Attended, true);
			else
				citizen->HappinessComponent->SetAttendStatus(EAttendStatus::Missed, true);
		}

		citizen->AIController->DefaultAction();
	}

	if (!bAffectUI)
		return;

	if (!Event->bRecurring)
		Faction->Events.RemoveSingle(*Event);

	SortEvents(Faction);
}

bool UEventsManager::UpcomingProtest(FFactionStruct* Faction)
{
	for (FEventStruct& event : Faction->Events) {
		if (event.Type != EEventType::Protest)
			continue;

		return true;
	}

	return false;
}

void UEventsManager::CreateWedding(int32 Hour)
{
	for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
		TArray<ACitizen*> citizens = faction.Citizens;
		TArray<ACitizen*> checked;

		for (int32 i = citizens.Num() - 1; i > -1; i--) {
			ACitizen* citizen = citizens[i];
			int32 lawValue = Camera->PoliticsManager->GetLawValue(faction.Name, "Same-Sex Laws");

			if (citizen->BioComponent->Partner == nullptr || citizen->BioComponent->bMarried || checked.Contains(citizen) || (lawValue != 2 && citizen->BioComponent->Sex == citizen->BioComponent->Partner->BioComponent->Sex))
				continue;

			ACitizen* partner = citizen->BioComponent->Partner.Get();
			checked.Add(citizen);
			checked.Add(partner);

			if (IsOnEventWhitelist(&faction, citizen) || citizen->Spirituality.Faith == "Fox" || partner->Spirituality.Faith == "Fox")
				continue;

			TArray<FPersonality*> personalities = Camera->CitizenManager->GetCitizensPersonalities(citizen);
			personalities.Append(Camera->CitizenManager->GetCitizensPersonalities(partner));

			float likelihood = 0.0f;
			for (FPersonality* personality : personalities)
				if (personality->Affects.Contains("Marriage"))
					likelihood += *personality->Affects.Find("Marriage");

			int32 chance = Camera->Stream.RandRange(80 / likelihood, 150 / likelihood);
			int32 likelihoodChance = likelihood * (10 + citizen->BioComponent->HoursTogetherWithPartner * 5);

			if (likelihoodChance < chance)
				continue;

			TArray<FString> faiths;

			if (citizen->Spirituality.Faith != "Atheist")
				faiths.Add(citizen->Spirituality.Faith);

			if (partner->Spirituality.Faith != "Atheist")
				faiths.Add(partner->Spirituality.Faith);

			if (faiths.IsEmpty())
				faiths.Append({ "Chicken", "Egg" });

			int32 index = Camera->Stream.RandRange(0, faiths.Num() - 1);
			FString chosenFaith = faiths[index];

			ABooster* chosenChurch = nullptr;
			TArray<FEventStruct> chosenDates;
			TArray<ACitizen*> chosenPriests;

			TArray<FEventStruct> weddingDates;
			FCalendarStruct date = Camera->Grid->AtmosphereComponent->Calendar;
			date.NextDay();
			for (int32 j = 0; j < 22; j++) {
				TArray<int32> hours = {  j, j + 1, j + 2 };

				FEventStruct eventDate;
				eventDate.Type = EEventType::Marriage;
				eventDate.Period = date.Period;
				eventDate.Day = date.Days[date.Index];
				eventDate.Hours = hours;

				if (IsEventAtDate(&faction, eventDate))
					continue;

				weddingDates.Add(eventDate);
			}

			for (ABuilding* building : faction.Buildings) {
				if (!building->IsA<ABooster>())
					continue;

				ABooster* church = Cast<ABooster>(building);

				if (!church->bHolyPlace || faiths[0] != chosenFaith || church->GetOccupied().IsEmpty())
					continue;

				TArray<FEventStruct> possibleDates;
				TArray<ACitizen*> possiblePriests;
				for (FEventStruct d : weddingDates) {
					possibleDates.Add(d);
					possiblePriests.Add(nullptr);
				}

				for (int32 j = possibleDates.Num() - 1; j > -1; j--) {
					if (IsEventAtDate(&faction, possibleDates[j], church)) {
						possibleDates.RemoveAt(j);
						possiblePriests.RemoveAt(j);

						continue;
					}

					for (int32 hour : possibleDates[j].Hours) {
						ACitizen* priest = nullptr;
						for (ACitizen* p : church->GetOccupied()) {
							if (!church->IsWorking(p, hour))
								continue;

							priest = p;

							break;
						}

						if (priest == nullptr) {
							possibleDates.RemoveAt(j);
							possiblePriests.RemoveAt(j);
						}
						else
							possiblePriests[j] = priest;
					}
				}

				if (possibleDates.IsEmpty())
					continue;

				if (chosenChurch == nullptr) {
					chosenChurch = church;
					chosenDates = possibleDates;
					chosenPriests = possiblePriests;

					continue;
				}

				double magnitude = citizen->AIController->GetClosestActor(400.0f, Camera->GetTargetActorLocation(citizen), chosenChurch->GetActorLocation(), church->GetActorLocation());

				if (magnitude <= 0.0f)
					continue;

				chosenChurch = church;
				chosenDates = possibleDates;
				chosenPriests = possiblePriests;
			}

			if (!IsValid(chosenChurch))
				continue;

			index = Camera->Stream.RandRange(0, chosenDates.Num() - 1);

			TArray<ACitizen*> whitelist = { citizen, partner, chosenPriests[index] };
			whitelist.Append(citizen->BioComponent->GetLikedFamily(false));
			whitelist.Append(partner->BioComponent->GetLikedFamily(false));

			CreateEvent(faction.Name, EEventType::Marriage, nullptr, chosenChurch, chosenDates[index].Period, chosenDates[index].Day, chosenDates[index].Hours, false, whitelist);
		}
	}
}

void UEventsManager::ActivateWeddingSystem(ABuilding* Building)
{
	Building->ParticleComponent->SetAsset(WeddingSystem);
	Building->ParticleComponent->SetVariableObject(TEXT("Callback"), Building);

	Building->ParticleComponent->Activate();
}