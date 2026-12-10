#include "Player/Managers/CitizenManager.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Misc/ScopeTryLock.h"

#include "AI/DiplosimAIController.h"
#include "AI/AIMovementComponent.h"
#include "AI/Citizen/Citizen.h"
#include "AI/Citizen/Components/BuildingComponent.h"
#include "AI/Citizen/Components/HappinessComponent.h"
#include "AI/Citizen/Components/BioComponent.h"
#include "Buildings/House.h"
#include "Buildings/Work/Defence/Wall.h"
#include "Buildings/Work/Service/Clinic.h"
#include "Buildings/Work/Service/FireStation.h"
#include "Buildings/Work/Service/School.h"
#include "Buildings/Work/Booster.h"
#include "Map/Grid.h"
#include "Map/AIVisualiser.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/ResourceManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Player/Managers/ArmyManager.h"
#include "Player/Managers/EventsManager.h"
#include "Player/Managers/PoliticsManager.h"
#include "Player/Managers/PoliceManager.h"
#include "Player/Managers/DiplosimTimerManager.h"
#include "Player/Managers/DiseaseManager.h"
#include "Player/Components/SaveGameComponent.h"
#include "Universal/HealthComponent.h"
#include "Universal/AttackComponent.h"
#include "Universal/DiplosimUserSettings.h"

UCitizenManager::UCitizenManager()
{
	PrimaryComponentTick.bCanEverTick = false;

	IssuePensionHour = 18;

	ReadJSONFile(FPaths::ProjectDir() + "/Content/Custom/Structs/Personalities.json");

	ReadJSONFile(FPaths::ProjectDir() + "/Content/Custom/Structs/Religions.json");
}

void UCitizenManager::ReadJSONFile(FString path)
{
	TSharedPtr<FJsonObject> jsonObject = MakeShareable(new FJsonObject());

	FString fileContents;
	FFileHelper::LoadFileToString(fileContents, *path);
	TSharedRef<TJsonReader<>> jsonReader = TJsonReaderFactory<>::Create(fileContents);

	if (!FJsonSerializer::Deserialize(jsonReader, jsonObject) || !jsonObject.IsValid())
		return;

	for (auto& element : jsonObject->Values) {
		for (auto& e : element.Value->AsArray()) {
			FPersonality personality;
			FReligionStruct religion;

			for (auto& v : e->AsObject()->Values) {
				uint8 index = 0;

				if (v.Value->Type == EJson::Array) {
					for (auto& ev : v.Value->AsArray()) {
						if (FString(element.Key) == "Personalities") {
							if (FString(v.Key) == "Likes")
								personality.Likes.Add(ev->AsString());
							else if (FString(v.Key) == "Dislikes")
								personality.Dislikes.Add(ev->AsString());
							else {
								FString key = "";
								float value = 1.0f;

								for (auto& bv : ev->AsObject()->Values) {
									if (FString(bv.Key) == "Affect")
										key = bv.Value->AsString();
									else
										value = bv.Value->AsNumber();
								}

								personality.Affects.Add(key, value);
							}
						}
						else {
							religion.Agreeable.Add(ev->AsString());
						}
					}
				}
				else if (v.Value->Type == EJson::String) {
					FString value = v.Value->AsString();

					if (FString(element.Key) == "Personalities")
						personality.Trait = value;
					else if (FString(element.Key) == "Religions")
						religion.Faith = value;
				}
				else {
					float value = v.Value->AsNumber();

					if (FString(v.Key) == "Aggressiveness")
						personality.Aggressiveness = value;
					else
						personality.Morale = value;
				}
			}

			if (FString(element.Key) == "Personalities")
				Personalities.Add(personality);
			else
				Religions.Add(religion);
		}
	}
}

void UCitizenManager::CitizenGeneralLoop(float DeltaTime)
{
	Async(EAsyncExecution::TaskGraph, [this, DeltaTime]() {
		FScopeTryLock lock(&CitizenGeneralLoopLock);
		if (!lock.IsLocked())
			return;

		if (Camera->SaveGameComponent->IsLoading()) {
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::CitizenLoop);

			return;
		}

		for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
			if (faction.Citizens.IsEmpty())
				continue;

			bool bIll = !Camera->DiseaseManager->GetIll(&faction, true).IsEmpty();

			int32 rebelCount = 0;
			int32 happinessCount = 0;

			int32 timeToCompleteDay = Camera->Grid->AtmosphereComponent->GetTimeToCompleteDay();

			TMap<FString, TArray<ACitizen*>> religions;
			TMap<FString, TArray<ACitizen*>> parties;
			for (ACitizen* citizen : faction.Citizens) {
				if (Camera->SaveGameComponent->IsLoading())
					return;

				if (!IsValid(citizen) || citizen->HealthComponent->GetHealth() == 0)
					continue;

				citizen->BuildingComponent->AllocatedBuildings.Empty();
				citizen->BuildingComponent->AllocatedBuildings = { citizen->BuildingComponent->School, citizen->BuildingComponent->Employment, citizen->BuildingComponent->House };

				TArray<ACitizen*> roommates = citizen->BuildingComponent->GetRoomates();

				if (citizen->BuildingComponent->CanFindAnything(timeToCompleteDay, &faction)) {
					for (ABuilding* building : faction.Buildings) {
						if (Camera->SaveGameComponent->IsLoading())
							return;

						if (!IsValid(building) || building->HealthComponent->GetHealth() == 0 || citizen->BuildingComponent->AllocatedBuildings.Contains(building) || (!building->IsA<AWork>() && !building->IsA<AHouse>()))
							continue;

						if (building->IsA<ASchool>())
							citizen->BuildingComponent->FindEducation(Cast<ASchool>(building), timeToCompleteDay);

						if (building->IsA<AWork>())
							citizen->BuildingComponent->FindJob(Cast<AWork>(building), timeToCompleteDay);

						if (building->IsA<AHouse>())
							citizen->BuildingComponent->FindHouse(Cast<AHouse>(building), timeToCompleteDay, roommates);
					}

					citizen->BuildingComponent->SetJobHouseEducation(timeToCompleteDay, roommates);
				}

				citizen->HappinessComponent->SetHappiness();
				happinessCount += citizen->HappinessComponent->GetHappiness();

				if (Camera->PoliticsManager->GetCitizenParty(citizen) == "Shell Breakers")
					rebelCount++;

				if (!IsValid(citizen->BuildingComponent->Employment))
					continue;

				if (citizen->BuildingComponent->Employment->IsA<AWall>())
					Cast<AWall>(citizen->BuildingComponent->Employment)->SetEmergency(!GetWorld()->GetAuthGameMode<ADiplosimGameModeBase>()->Enemies.IsEmpty() || !faction.Rebels.IsEmpty());
				else if (citizen->BuildingComponent->Employment->IsA<AClinic>())
					Cast<AClinic>(citizen->BuildingComponent->Employment)->SetEmergency(bIll);
				else if (citizen->BuildingComponent->Employment->IsA<AFireStation>()) {
					AFireStation* station = Cast<AFireStation>(citizen->BuildingComponent->Employment);
					station->SetEmergency(!faction.BuildingsOnFire.IsEmpty());

					if (station->bEmergency)
						station->Production(nullptr);
				}

				TArray<ACitizen*>* citizens = religions.Find(citizen->Spirituality.Faith);
				if (citizens == nullptr)
					religions.Add(citizen->Spirituality.Faith, { citizen });
				else
					citizens->Add(citizen);

				FString party = Camera->PoliticsManager->GetCitizenParty(citizen);
				citizens = parties.Find(party);
				if (citizens == nullptr)
					parties.Add(party, { citizen });
				else
					citizens->Add(citizen);
			}

			float rebelsPerc = rebelCount / (float)faction.Citizens.Num();

			if (rebelsPerc > 0.33f)
				Camera->PoliticsManager->ChooseRebellionType(&faction, DeltaTime);

			if (faction.Name == Camera->ColonyName) {
				if (religions.Num() == 1 && parties.Num() == 1)
					Camera->UnlockAchievement("WholeEgg");

				float happinessPerc = happinessCount / (faction.Citizens.Num() * 100.0f);

				Async(EAsyncExecution::TaskGraphMainTick, [this, happinessPerc, rebelsPerc]() { Camera->UpdateUI(happinessPerc, rebelsPerc); });
			}
		}
	});
}

void UCitizenManager::CalculateGoalInteractions()
{
	Async(EAsyncExecution::TaskGraph, [this]() {
		FScopeTryLock lock(&GoalInteractionsLock);
		if (!lock.IsLocked())
			return;

		if (Camera->SaveGameComponent->IsLoading()) {
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::Interactions);

			return;
		}

		for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
			TArray<ACitizen*> citizens = faction.Citizens;

			for (ACitizen* citizen : citizens) {
				if (Camera->SaveGameComponent->IsLoading())
					return;

				AActor* actor = citizen->AIController->MoveRequest.GetGoalActor();

				if (!IsValid(citizen) || !IsValid(actor) || citizen->HealthComponent->GetHealth() <= 0 || IsValid(citizen->BuildingComponent->BuildingAt) || faction.Police.Arrested.Contains(citizen) || !citizen->AttackComponent->OverlappingEnemies.IsEmpty())
					continue;

				if (!citizen->CanReach(actor, citizen->GetReach()))
					continue;

				FString factionName = faction.Name;
				Async(EAsyncExecution::TaskGraphMainTick, [this, citizen, actor, factionName]() {
					FFactionStruct* faction = Camera->ConquestManager->GetFaction(factionName);

					if (actor->IsA<AResource>() && Camera->TimerManager->FindTimer("Harvest", citizen) == nullptr) {
						AResource* r = Cast<AResource>(actor);

						citizen->StartHarvestTimer(r);
					}
					else if (actor->IsA<ABuilding>() && citizen->BuildingComponent->BuildingAt != actor) {
						ABuilding* b = Cast<ABuilding>(actor);

						b->Enter(citizen);
					}
					else if (!citizen->bConversing && actor->IsA<ACitizen>() && Camera->PoliceManager->IsInAPoliceReport(citizen, faction) && Camera->PoliceManager->IsPoliceOfficer(citizen)) {
						StartConversation(faction, citizen, Cast<ACitizen>(actor), true);
					}
				});
			}
		}
	});
}

void UCitizenManager::CalculateConversationInteractions()
{
	Async(EAsyncExecution::TaskGraph, [this]() {
		FScopeTryLock lock(&ConversationInteractionsLock);
		if (!lock.IsLocked())
			return;

		if (Camera->SaveGameComponent->IsLoading()) {
			Camera->SaveGameComponent->LoadGameCallback(EAsyncLoop::Conversations);

			return;
		}

		for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
			TArray<ACitizen*> citizens = faction.Citizens;

			for (ACitizen* citizen : citizens) {
				if (Camera->SaveGameComponent->IsLoading())
					return;

				if (!IsValid(citizen) || citizen->HealthComponent->GetHealth() <= 25 || citizen->bConversing || citizen->bSleep || faction.Police.Arrested.Contains(citizen) || !citizen->AttackComponent->OverlappingEnemies.IsEmpty() || (IsValid(citizen->BuildingComponent->Employment) && citizen->BuildingComponent->Employment->bEmergency) || *citizen->HappinessComponent->DecayingHappiness.Find(EHappinessType::Conversation) != 0)
					continue;
				
				if (!Camera->PoliceManager->IsInAPoliceReport(citizen, &faction) && Camera->Stream.RandRange(0, 1000) == 1000) {
					FOverlapsStruct requestedOverlaps;
					requestedOverlaps.bCitizens = true;

					TArray<AActor*> actors = Camera->Grid->AIVisualiser->GetOverlaps(Camera, citizen, citizen->GetReach(), requestedOverlaps, EFactionType::Same, &faction);
					TArray<ACitizen*> citizensToTalkTo;

					for (AActor* actor : actors) {
						if (Camera->SaveGameComponent->IsLoading())
							return;

						ACitizen* c = Cast<ACitizen>(actor);

						if (c->bConversing || c->bSleep || c->HealthComponent->GetHealth() <= 25 || !c->AttackComponent->OverlappingEnemies.IsEmpty() || *c->HappinessComponent->DecayingHappiness.Find(EHappinessType::Conversation) != 0 || Camera->PoliceManager->IsInAPoliceReport(c, &faction))
							continue;

						citizensToTalkTo.Add(c);
					}

					if (citizensToTalkTo.IsEmpty())
						continue;

					int32 index = Camera->Stream.RandRange(0, citizensToTalkTo.Num() - 1);

					StartConversation(&faction, citizen, citizensToTalkTo[index], false);
				}
			}
		}
	});
}

//
// House
//
void UCitizenManager::UpdateAllTypeAmount(FString FactionName, TSubclassOf<class ABuilding> BuildingType, float NewAmount)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	for (ABuilding* building : faction->Buildings) {
		if (!building->IsA(BuildingType))
			continue;

		for (FCapacityStruct& capacityStruct : building->Occupied)
			capacityStruct.Amount = NewAmount;
	}

	faction->BuildingClassAmount.Add(BuildingType, NewAmount);
}

//
// Death
//
void UCitizenManager::ClearCitizen(ACitizen* Citizen)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction("", Citizen);

	if (faction->Police.Arrested.Contains(Citizen))
		faction->Police.Arrested.Remove(Citizen);

	for (FPartyStruct& party : faction->Politics.Parties) {
		if (!party.Members.Contains(Citizen))
			continue;

		if (party.Leader == Citizen)
			party.Leader = nullptr;

		party.Members.Remove(Citizen);

		Async(EAsyncExecution::TaskGraphMainTick, [this, party]() { Camera->UpdateCitizenInfoDisplay(EInfoUpdate::Party, { TTuple<FString, int32>(party.Party, party.Members.Num()) }, IsValid(party.Leader) ? party.Leader->BioComponent->Name : ""); });

		break;
	}

	Camera->PoliticsManager->ClearRepresentative(faction, Citizen);

	for (ACitizen* citizen : Citizen->BioComponent->GetLikedFamily(false)) {
		int32 value = -12;

		if (citizen->BioComponent->Partner == Citizen)
			value = -20;

		citizen->HappinessComponent->SetDecayingHappiness(EHappinessType::FamilyDeath, value);
	}

	FOverlapsStruct requestedOverlaps;
	requestedOverlaps.GetCitizenInteractions(false, false);

	TArray<AActor*> actors = Camera->Grid->AIVisualiser->GetOverlaps(Camera, Citizen, Citizen->Range, requestedOverlaps, EFactionType::Same);

	for (AActor* actor : actors) {
		ACitizen* citizen = Cast<ACitizen>(actor);

		if (citizen->HealthComponent->GetHealth() <= 0 || citizen->IsHidden())
			continue;

		bool bIsCruel = false;

		for (FPersonality* personality : GetCitizensPersonalities(citizen))
			if (personality->Trait == "Cruel")
				bIsCruel = true;

		int32 happinessValue = -6;

		if (bIsCruel)
			happinessValue = 6;

		citizen->HappinessComponent->SetDecayingHappiness(EHappinessType::WitnessedDeath, happinessValue);
	}

	for (FPersonality* personality : GetCitizensPersonalities(Citizen)) {
		personality->Citizens.Remove(Citizen);

		Async(EAsyncExecution::TaskGraphMainTick, [this, personality]() { Camera->UpdateCitizenInfoDisplay(EInfoUpdate::Personality, { TTuple<FString, int32>(personality->Trait, personality->Citizens.Num()) }); });
	}

	if (IsValid(Citizen->BuildingComponent->Employment))
		Citizen->BuildingComponent->Employment->RemoveCitizen(Citizen);

	if (IsValid(Citizen->BuildingComponent->House))
		Citizen->BuildingComponent->RemoveCitizenFromHouse(Citizen);

	if (IsValid(Citizen->BuildingComponent->BuildingAt))
		Citizen->BuildingComponent->BuildingAt->Inside.Remove(Citizen);

	Camera->ArmyManager->RemoveFromArmy(Citizen);

	Async(EAsyncExecution::TaskGraphMainTick, [this, Citizen, faction]() { Camera->UpdateCitizenInfoDisplay(EInfoUpdate::Religion, { TTuple<FString, int32>(Citizen->Spirituality.Faith, Camera->CitizenManager->GetCitizensOfReligion(faction->Name, Citizen->Spirituality.Faith).Num()) }); });
}

//
// Work
//
void UCitizenManager::CheckWorkStatus(int32 Hour)
{
	for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
		for (ACitizen* citizen : faction.Citizens) {
			int32 h = Hour - 1;
			if (h < 0)
				h += 24;

			if (citizen->BuildingComponent->HoursWorked.Contains(h))
				citizen->BuildingComponent->HoursWorked.Remove(h);

			if (IsValid(citizen->BuildingComponent->Employment) && citizen->BuildingComponent->Employment->IsWorking(citizen, h))
				citizen->BuildingComponent->HoursWorked.Add(h, citizen->BuildingComponent->Employment->GetAmount(citizen));
		}

		for (ABuilding* building : faction.Buildings) {
			if (!IsValid(building) || !building->IsA<AWork>())
				continue;

			Cast<AWork>(building)->CheckWorkStatus(Hour);
		}
	}
}

void UCitizenManager::AISetupRadioTowerBroadcasts(FFactionStruct* Faction)
{
	ACitizen* citizen = Faction->Citizens[Camera->Stream.RandRange(0, Faction->Citizens.Num() - 1)];
	bool bParty = Camera->Stream.RandRange(0, 1) == 1 ? true : false;

	for (ABuilding* building : Faction->Buildings) {
		if (!building->IsA(RadioTowerClass))
			continue;

		ABooster* radioTower = Cast<ABooster>(building);

		if (radioTower->AISetTypeCooldown > 0) {
			radioTower->AISetTypeCooldown--;

			continue;
		}

		if (!building->GetOccupied().IsEmpty())
			continue;

		FString type = bParty ? Camera->PoliticsManager->GetCitizenParty(citizen) : citizen->Spirituality.Faith;
		radioTower->SetBroadcastType(type);

		radioTower->AISetTypeCooldown = Camera->Grid->AtmosphereComponent->GetTimeToCompleteDay();
	}
}

//
// Citizen
//
void UCitizenManager::CheckUpkeepCosts()
{
	for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
		for (ACitizen* citizen : faction.Citizens) {
			float amount = 0.0f;

			for (auto element : citizen->BuildingComponent->HoursWorked)
				amount += element.Value;

			citizen->Balance += FMath::RoundHalfFromZero(amount);
			Camera->ResourceManager->TakeUniversalResource(&faction, Camera->ResourceManager->Money, amount, -100000);
		}

		for (ABuilding* building : faction.Buildings) {
			if (!building->IsA<AHouse>())
				continue;

			for (ACitizen* citizen : building->GetOccupied())
				Cast<AHouse>(building)->CollectRent(&faction, citizen);
		}
	}
}

void UCitizenManager::CheckCitizenStatus(int32 Hour)
{
	for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
		for (ACitizen* citizen : faction.Citizens) {
			if (citizen->HoursSleptToday.Contains(Hour))
				citizen->HoursSleptToday.Remove(Hour);

			if (citizen->bSleep)
				citizen->HoursSleptToday.Add(Hour);

			if (citizen->HoursSleptToday.Num() < citizen->IdealHoursSlept && !citizen->bSleep && (!IsValid(citizen->BuildingComponent->Employment) || !citizen->BuildingComponent->Employment->IsWorking(citizen)) && IsValid(citizen->BuildingComponent->House) && citizen->BuildingComponent->BuildingAt == citizen->BuildingComponent->House) {
				citizen->bSleep = true;

				citizen->Snore(true);
			}
			else if (citizen->bSleep) {
				citizen->bSleep = false;

				FTimerStruct* timer = Camera->TimerManager->FindTimer("Snore", citizen);

				if (timer != nullptr)
					timer->Actor = nullptr;
			}

			citizen->HappinessComponent->DecayHappiness();
			citizen->BioComponent->IncrementHoursTogetherWithPartner();
		}
	}

	Camera->EventsManager->CreateWedding(Hour);
}

void UCitizenManager::IssuePensions(int32 Hour)
{
	if (Hour != IssuePensionHour)
		return;

	for (FFactionStruct& faction : Camera->ConquestManager->Factions) {
		int32 value = Camera->PoliticsManager->GetLawValue(faction.Name, "Pension");

		if (value == 0)
			continue;

		for (ACitizen* citizen : faction.Citizens)
			if (citizen->BioComponent->Age >= Camera->PoliticsManager->GetLawValue(faction.Name, "Pension Age"))
				citizen->Balance += value;
	}
}

//
// Conversations
//
USoundBase* UCitizenManager::GetConversationSound(ACitizen* Citizen)
{
	Citizen->bConversing = true;
	Citizen->AIController->StopMovement();

	int32 index = Camera->Stream.RandRange(0, Citizen->NormalConversations.Num() - 1);
	USoundBase* convo = Citizen->NormalConversations[index];

	for (FPersonality* personality : GetCitizensPersonalities(Citizen)) {
		if (personality->Trait != "Inept")
			continue;

		index = Camera->Stream.RandRange(0, Citizen->IneptIdiotConversations.Num() - 1);

		convo = Citizen->IneptIdiotConversations[index];

		break;
	}

	return convo;
}

void UCitizenManager::StartConversation(FFactionStruct* Faction, ACitizen* Citizen1, ACitizen* Citizen2, bool bArrest)
{
	Citizen1->MovementComponent->ActorToLookAt = Citizen2;
	Citizen2->MovementComponent->ActorToLookAt = Citizen1;

	USoundBase* convo1 = GetConversationSound(Citizen1);
	USoundBase* convo2 = GetConversationSound(Citizen2);
	
	TArray<FTimerParameterStruct> params;
	Camera->TimerManager->SetParameter(*Faction, params);
	Camera->TimerManager->SetParameter(Citizen1, params);
	Camera->TimerManager->SetParameter(Citizen2, params);

	if (bArrest)
		Camera->TimerManager->CreateTimer(Citizen1->GetName() + "Arrest", Camera, 4.0f, "Arrest", params, false, true);
	else
		Camera->TimerManager->CreateTimer(Citizen1->GetName() + "Interact", Camera, 6.0f, "Interact", params, false);

	Camera->AudioManager->PlayAmbientSound("Conversation", Citizen1, convo1, Citizen1->Camera->GetTargetActorLocation(Citizen1), true, false, Citizen1->VoicePitch);
	if (!bArrest)
		Camera->AudioManager->PlayAmbientSound("Conversation", Citizen2, convo1, Citizen2->Camera->GetTargetActorLocation(Citizen2), true, false, Citizen2->VoicePitch);
}

void UCitizenManager::Interact(FFactionStruct Faction, ACitizen* Citizen1, ACitizen* Citizen2)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(Faction.Name);

	Citizen1->bConversing = false;
	Citizen2->bConversing = false;

	int32 count = 0;

	float citizen1Aggressiveness = 0;
	float citizen2Aggressiveness = 0;

	PersonalityComparison(Citizen1, Citizen2, count, citizen1Aggressiveness, citizen2Aggressiveness);

	int32 chance = Camera->Stream.RandRange(0, 100);
	int32 positiveConversationLikelihood = 50 + count * 25;

	int32 happinessValue = 12;

	if (chance > positiveConversationLikelihood) {
		happinessValue = -12;

		Camera->PoliceManager->CalculateIfFight(faction, Citizen1, Citizen2, citizen1Aggressiveness, citizen2Aggressiveness);
	}

	Citizen1->HappinessComponent->SetDecayingHappiness(EHappinessType::Conversation, happinessValue);
	Citizen2->HappinessComponent->SetDecayingHappiness(EHappinessType::Conversation, happinessValue);
}

//
// Genetics
//
void UCitizenManager::Pray(FString FactionName)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	bool bPass = Camera->ResourceManager->TakeUniversalResource(faction, Camera->ResourceManager->Money, GetPrayCost(FactionName), 0);

	if (!bPass) {
		Camera->ShowWarning("Cannot afford");

		return;
	}

	IncrementPray(*faction, "Good", 1);
}

int32 UCitizenManager::GetPrayCost(FString FactionName)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	int32 cost = 50;

	for (int32 i = 0; i < faction->PrayStruct.Good; i++)
		cost *= 1.15;

	return cost;
}

void UCitizenManager::Sacrifice(FString FactionName)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	if (faction->Citizens.IsEmpty()) {
		Camera->ShowWarning("Cannot afford");

		return;
	}

	int32 index = Camera->Stream.RandRange(0, faction->Citizens.Num() - 1);
	ACitizen* citizen = faction->Citizens[index];

	Camera->TimerManager->RemoveTimer("Energy", citizen);
	Camera->TimerManager->RemoveTimer("Eat", citizen);

	citizen->AIController->StopMovement();
	citizen->MovementComponent->SetMaxSpeed(0.0f);

	UNiagaraComponent* component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), SacrificeSystem, citizen->MovementComponent->GetMovementTransform().GetLocation());

	TArray<FTimerParameterStruct> params1;
	Camera->TimerManager->SetParameter(1000, params1);
	Camera->TimerManager->SetParameter(Camera, params1);
	Camera->TimerManager->SetParameter(citizen->AttackComponent->OnHitSound, params1);

	Camera->TimerManager->CreateTimer("Sacrifice", citizen, 4.0f, "TakeHealth", params1, false);

	IncrementPray(*faction, "Bad", 1);
}

void UCitizenManager::IncrementPray(FFactionStruct Faction, FString Type, int32 Increment)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(Faction.Name);

	if (Type == "Good")
		faction->PrayStruct.Good = FMath::Max(faction->PrayStruct.Good + Increment, 0);
	else
		faction->PrayStruct.Bad = FMath::Max(faction->PrayStruct.Bad + Increment, 0);

	if (Increment != -1)
		SetPrayTimer(Faction, Type);
}

TArray<ACitizen*> UCitizenManager::GetCitizensOfReligion(FString FactionName, FString ReligionName)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	TArray<ACitizen*> citizens;

	for (ACitizen* citizen : faction->Citizens)
		if (citizen->HealthComponent->GetHealth() > 0 && citizen->Spirituality.Faith == ReligionName)
			citizens.Add(citizen);

	return citizens;
}

void UCitizenManager::SetPrayTimer(FFactionStruct Faction, FString Type)
{
	int32 timeToCompleteDay = Camera->Grid->AtmosphereComponent->GetTimeToCompleteDay();

	TArray<FTimerParameterStruct> params;
	Camera->TimerManager->SetParameter(Faction, params);
	Camera->TimerManager->SetParameter(Type, params);
	Camera->TimerManager->SetParameter(-1, params);

	Camera->TimerManager->CreateTimer("Pray", Camera, timeToCompleteDay, "IncrementPray", params, false);
}

//
// Personality
//
bool UCitizenManager::HasPersonality(ACitizen* Citizen, FString PersonalityName)
{
	for (FPersonality* personality : GetCitizensPersonalities(Citizen))
		if (personality->Trait == PersonalityName)
			return true;

	return false;
}

TArray<ACitizen*> UCitizenManager::GetCitizensOfPersonality(FString FactionName, FString PersonalityName)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	TArray<ACitizen*> citizens;

	FPersonality personality;
	personality.Trait = PersonalityName;

	int32 index = Personalities.Find(personality);

	for (ACitizen* citizen : Personalities[index].Citizens)
		if (faction->Citizens.Contains(citizen))
			citizens.Add(citizen);

	return citizens;
}

TArray<FPersonality*> UCitizenManager::GetCitizensPersonalities(ACitizen* Citizen)
{
	TArray<FPersonality*> personalities;

	for (FPersonality& personality : Personalities) {
		if (!personality.Citizens.Contains(Citizen))
			continue;

		personalities.Add(&personality);
	}

	return personalities;
}

bool UCitizenManager::CanGiveCruelPersonality(FFactionStruct* Faction)
{
	if (!Camera->Settings->GetCanBeEvil() || Faction->Citizens.Num() < 4)
		return false;

	float numCruel = 0.0f;

	for (ACitizen* citizen : Faction->Citizens) {
		TArray<FPersonality*> personalities = GetCitizensPersonalities(citizen);

		bool bIsCruel = false;

		for (FPersonality* personality : personalities) {
			if (personality->Trait != "Cruel")
				continue;

			bIsCruel = true;

			break;
		}

		if (bIsCruel)
			numCruel++;
	}

	float cruelPerc = numCruel / Faction->Citizens.Num();

	return cruelPerc <= 0.25f;
}

float UCitizenManager::GetAggressiveness(ACitizen* Citizen)
{
	TArray<FPersonality*> citizenPersonalities = GetCitizensPersonalities(Citizen);
	float citizenAggressiveness = 0;

	for (FPersonality* personality : citizenPersonalities)
		citizenAggressiveness += personality->Aggressiveness / citizenPersonalities.Num();

	return citizenAggressiveness;
}

void UCitizenManager::PersonalityComparison(ACitizen* Citizen1, ACitizen* Citizen2, int32& Likeness, float& Citizen1Aggressiveness, float& Citizen2Aggressiveness)
{
	TArray<FPersonality*> citizen1Personalities = GetCitizensPersonalities(Citizen1);
	TArray<FPersonality*> citizen2Personalities = GetCitizensPersonalities(Citizen2);

	for (FPersonality* personality : citizen1Personalities) {
		Citizen1Aggressiveness += personality->Aggressiveness / citizen1Personalities.Num();

		for (FPersonality* p : citizen2Personalities) {
			Citizen2Aggressiveness += p->Aggressiveness / citizen2Personalities.Num();

			if (personality->Trait == p->Trait)
				Likeness += 2;
			else if (personality->Likes.Contains(p->Trait))
				Likeness++;
			else if (personality->Dislikes.Contains(p->Trait))
				Likeness--;
		}
	}
}

void UCitizenManager::PersonalityComparison(ACitizen* Citizen1, ACitizen* Citizen2, int32& Likeness)
{
	TArray<FPersonality*> citizen1Personalities = GetCitizensPersonalities(Citizen1);
	TArray<FPersonality*> citizen2Personalities = GetCitizensPersonalities(Citizen2);

	for (FPersonality* personality : citizen1Personalities) {
		for (FPersonality* p : citizen2Personalities) {
			if (personality->Trait == p->Trait)
				Likeness += 2;
			else if (personality->Likes.Contains(p->Trait))
				Likeness++;
			else if (personality->Dislikes.Contains(p->Trait))
				Likeness--;
		}
	}
}