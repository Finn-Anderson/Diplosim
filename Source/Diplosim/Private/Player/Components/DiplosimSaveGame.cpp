#include "Player/Components/DiplosimSaveGame.h"

#include "NiagaraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Camera/CameraShakeSourceComponent.h"
#include "Components/AudioComponent.h"

#include "AI/Clone.h"
#include "AI/Enemy.h"
#include "AI/AIMovementComponent.h"
#include "AI/DiplosimAIController.h"
#include "AI/AISpawner.h"
#include "AI/Citizen/Citizen.h"
#include "AI/Citizen/Components/BuildingComponent.h"
#include "AI/Citizen/Components/HappinessComponent.h"
#include "AI/Citizen/Components/BioComponent.h"
#include "Buildings/Misc/Broch.h"
#include "Buildings/Misc/Parliament.h"
#include "Buildings/Misc/Road.h"
#include "Buildings/Misc/Special/Special.h"
#include "Buildings/Work/Production/Farm.h"
#include "Buildings/Work/Service/Builder.h"
#include "Buildings/Work/Service/Trader.h"
#include "Buildings/Work/Service/Stockpile.h"
#include "Buildings/Work/Defence/Tower.h"
#include "Map/Grid.h"
#include "Map/AIInstancedStaticMeshComponent.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Map/Atmosphere/NaturalDisasterComponent.h"
#include "Map/Atmosphere/Clouds.h"
#include "Map/AIVisualiser.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/CameraShakeManager.h"
#include "Player/Managers/CitizenManager.h"
#include "Player/Managers/ConstructionManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Player/Managers/PoliticsManager.h"
#include "Player/Managers/ArmyManager.h"
#include "Player/Managers/DiplosimTimerManager.h"
#include "Player/Managers/DiseaseManager.h"
#include "Player/Managers/EventsManager.h"
#include "Player/Components/CameraMovementComponent.h"
#include "Player/Components/BuildComponent.h"
#include "Player/Components/SaveGameComponent.h"
#include "Player/Components/DiplomacyComponent.h"
#include "Universal/EggBasket.h"
#include "Universal/HealthComponent.h"
#include "Universal/AttackComponent.h"
#include "Universal/Projectile.h"

//
// Saving
//
int32 UDiplosimSaveGame::SaveGame(ACamera* Camera, int32 Index, FString ID)
{
	TArray<AActor*> foundActors;

	ADiplosimGameModeBase* gamemode = Camera->GetWorld()->GetAuthGameMode<ADiplosimGameModeBase>();

	TArray<AActor*> actors = { Camera, Camera->Grid, gamemode };
	TArray<AActor*> potentialWetActors;

	UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), AEggBasket::StaticClass(), foundActors);
	actors.Append(foundActors);
	potentialWetActors.Append(foundActors);

	UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), AAI::StaticClass(), foundActors);
	actors.Append(foundActors);

	UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), AResource::StaticClass(), foundActors);
	actors.Append(foundActors);

	UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), ABuilding::StaticClass(), foundActors);
	actors.Append(foundActors);
	potentialWetActors.Append(foundActors);

	UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), AAISpawner::StaticClass(), foundActors);
	actors.Append(foundActors);
	potentialWetActors.Append(foundActors);

	UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), AProjectile::StaticClass(), foundActors);
	actors.Append(foundActors);

	Saves[Index].EmptyData();
	int32 citizenNum = 0;

	for (AActor* actor : actors)
	{
		if (!IsValid(actor) || actor->IsPendingKillPending() || (Camera->BuildComponent->Buildings.Contains(actor) && !actor->IsA<ABroch>()))
			continue;

		FActorSaveData actorData;
		actorData.Name = actor->GetName();
		actorData.Class = actor->GetClass();
		actorData.Transform = actor->GetActorTransform();

		for (FCameraShakeStruct shakeStruct : Camera->CameraShakeManager->GetCameraShakeSructs(actor)) {
			if (shakeStruct.ID == "Particle")
				continue;

			FCameraShakeData shakeData;
			shakeData.ID = shakeStruct.ID;
			shakeData.bFollowLocation = shakeStruct.bFollowLocation;
			shakeData.Time = shakeStruct.Time;

			for (const UCameraShakeSourceComponent* component : shakeStruct.Components) {
				FCameraShakeComponentData componentData;
				componentData.Class = component->CameraShake;
				componentData.Location = component->GetComponentLocation();
				componentData.InnerRadius = component->InnerAttenuationRadius;
				componentData.OuterRadius = component->OuterAttenuationRadius;

				shakeData.CameraShakeComponentData.Add(componentData);
			}

			actorData.Shakes.Add(shakeData);
		}

		for (FAmbientSoundStruct soundStruct : Camera->AudioManager->GetAmbientSoundSructs(actor)) {
			if (soundStruct.ID == "Particle")
				continue;

			FAmbientSoundData soundData;
			soundData.ID = soundStruct.ID;
			soundData.bFollowLocation = soundStruct.bFollowLocation;
			soundData.bLoop = soundStruct.bLoop;
			soundData.Time = soundStruct.Time;

			for (const UAudioComponent* component : soundStruct.Components) {
				FAudioComponentData componentData;
				componentData.Class = component->Sound;
				componentData.Location = component->GetComponentLocation();
				componentData.Pitch = component->PitchMultiplier;

				soundData.AmbientSoundComponentData.Add(componentData);
			}

			actorData.Sounds.Add(soundData);
		}

		if (actor->IsA<AGrid>())
			SaveWorld(actorData, actor, Index, potentialWetActors);
		else if (actor->IsA<AResource>())
			SaveResource(Camera, actorData, actor, Index);
		else if (actor->IsA<ACamera>()) {
			SaveCamera(actorData, actor, Index);

			SaveCitizenManager(actorData, actor, Index);

			SaveFactions(actorData, actor, Index);
		}
		else if (actor->IsA<ADiplosimGameModeBase>())
			SaveGamemode(actorData, actor, Index);
		else if (actor->IsA<AAI>()) {
			FAIData aiData;
			SaveAI(Camera, actorData, aiData, actor, Index);

			if (actor->IsA<ACitizen>()) {
				SaveCitizen(Camera, actorData, aiData, actor, Index);

				citizenNum++;
			}

			actorData.dataIndex = Saves[Index].AIData.Add(aiData);
		}
		else if (actor->IsA<ABuilding>())
			SaveBuilding(Camera, actorData, actor, Index);
		else if (actor->IsA<AProjectile>())
			SaveProjectile(actorData, actor, Index);
		else if (actor->IsA<AAISpawner>())
			SaveAISpawner(actorData, actor, Index);

		SaveTimers(Camera, actorData, actor);

		SaveComponents(actorData, actor, Index);

		Saves[Index].SavedActors.Add(actorData);
	}

	Camera->SaveGameComponent->CompressAndSave(ID, this);

	return citizenNum;
}

void UDiplosimSaveGame::SaveWorld(FActorSaveData& ActorData, AActor* Actor, int32 Index, TArray<AActor*> PotentialWetActors)
{
	AGrid* grid = Cast<AGrid>(Actor);
	FWorldSaveData worldSaveData;
	worldSaveData.WorldTimer = grid->GetWorld()->GetTimeSeconds();
	
	worldSaveData.Size = grid->Size;
	worldSaveData.Chunks = grid->Chunks;

	worldSaveData.Stream = grid->Camera->Stream;

	worldSaveData.LavaSpawnLocations = grid->LavaSpawnLocations;
	worldSaveData.WaterfallSpawnLocations = grid->WaterfallSpawnLocations;
	worldSaveData.WaterfallRotations = grid->WaterfallRotations;

	if (Tiles.IsEmpty()) {
		for (TArray<FTileStruct>& row : grid->Storage) {
			for (FTileStruct& tile : row) {
				FTileData t;
				t.Level = tile.Level;
				t.Fertility = tile.Fertility;
				t.X = tile.X;
				t.Y = tile.Y;
				t.Rotation = tile.Rotation;
				t.bRamp = tile.bRamp;
				t.bRiver = tile.bRiver;
				t.bEdge = tile.bEdge;
				t.bMineral = tile.bMineral;
				t.bUnique = tile.bUnique;

				Tiles.Add(t);
			}
		}
	}

	TArray<UHierarchicalInstancedStaticMeshComponent*> hisms = { grid->HISMFlatGround, grid->HISMGround, grid->HISMLava, grid->HISMRampGround, grid->HISMRiver };

	UCloudComponent* clouds = grid->AtmosphereComponent->Clouds;

	for (UHierarchicalInstancedStaticMeshComponent* hism : hisms) {
		FHISMData data;
		data.Name = hism->GetName();

		for (int32 i = 0; i < hism->GetInstanceCount(); i++) {
			FTransform transform;
			hism->GetInstanceTransform(i, transform);

			data.Transforms.Add(transform);

			if (hism == grid->HISMLava || hism == grid->HISMRiver)
				continue;

			FWetnessStruct wetnessStruct;
			wetnessStruct.Component = hism;
			wetnessStruct.Instance = i;

			auto node = clouds->WetnessStruct.FindNode(wetnessStruct);

			if (node == nullptr)
				continue;

			FWetnessStruct& wetness = node->GetValue();

			FWetnessData wetnessData;
			wetnessData.Location = transform.GetLocation();
			wetnessData.Value = wetness.Value;
			wetnessData.Increment = wetness.Increment;

			worldSaveData.CloudsData.WetnessData.Add(wetnessData);
		}

		data.CustomDataValues = hism->PerInstanceSMCustomData;

		worldSaveData.HISMData.Add(data);
	}

	worldSaveData.AtmosphereData.Calendar = grid->AtmosphereComponent->Calendar;
	worldSaveData.AtmosphereData.WindRotation = grid->AtmosphereComponent->WindRotation;
	worldSaveData.AtmosphereData.WindSpeed = grid->AtmosphereComponent->WindSpeed;
	worldSaveData.AtmosphereData.TargetWindSpeed = grid->AtmosphereComponent->TargetWindSpeed;
	worldSaveData.AtmosphereData.SunRotation = grid->AtmosphereComponent->Sun->GetRelativeRotation();
	worldSaveData.AtmosphereData.MoonRotation = grid->AtmosphereComponent->Moon->GetRelativeRotation();
	worldSaveData.AtmosphereData.WaterClasses.Empty();
	for (auto& element : grid->AtmosphereComponent->WaterComponents)
		worldSaveData.AtmosphereData.WaterClasses.Add(element.Key->GetAsset(), element.Value->GetName());

	worldSaveData.NaturalDisasterData.DisasterChance = grid->AtmosphereComponent->NaturalDisasterComponent->DisasterChance;
	worldSaveData.NaturalDisasterData.Frequency = grid->AtmosphereComponent->NaturalDisasterComponent->Frequency;
	worldSaveData.NaturalDisasterData.Intensity = grid->AtmosphereComponent->NaturalDisasterComponent->Intensity;
	worldSaveData.NaturalDisasterData.bRedSun = grid->AtmosphereComponent->NaturalDisasterComponent->bRedSun;
	worldSaveData.NaturalDisasterData.VolcanoMagnitude = grid->AtmosphereComponent->NaturalDisasterComponent->VolcanoMagnitude;

	for (AActor* a : PotentialWetActors) {
		FWetnessStruct wetnessStruct;
		wetnessStruct.Component = a->FindComponentByClass<UStaticMeshComponent>();

		auto node = clouds->WetnessStruct.FindNode(wetnessStruct);

		if (node == nullptr)
			continue;

		FWetnessStruct& wetness = node->GetValue();

		FWetnessData wetnessData;
		wetnessData.Location = a->GetActorLocation();
		wetnessData.Value = wetness.Value;
		wetnessData.Increment = wetness.Increment;

		worldSaveData.CloudsData.WetnessData.Add(wetnessData);
	}

	for (const FCloudStruct& cloud : grid->AtmosphereComponent->Clouds->Clouds) {
		FTransform transform = cloud.HISMCloud->GetRelativeTransform();
		transform.SetScale3D(cloud.Scale);

		FCloudData data;
		data.Transform = transform;
		data.Distance = cloud.Distance;
		data.bPrecipitation = cloud.Precipitation != nullptr;
		data.bHide = cloud.bHide;
		data.lightningFrequency = cloud.lightningFrequency;
		data.lightningTimer = cloud.lightningTimer;
		data.Opacity = cloud.HISMCloud->GetCustomPrimitiveData().Data[0];
		data.Intensity = cloud.Intensity;

		data.HISMData.Name = cloud.HISMCloud->GetName();
		for (int32 i = 0; i < cloud.HISMCloud->GetInstanceCount(); i++) {
			FTransform t;
			cloud.HISMCloud->GetInstanceTransform(i, t);

			data.HISMData.Transforms.Add(t);
		}

		worldSaveData.CloudsData.CloudData.Add(data);
	}

	for (AAI* bird : grid->Birds)
		worldSaveData.BirdNames.Add(bird->GetName());

	Saves[Index].WorldData = worldSaveData;
}

void UDiplosimSaveGame::SaveResource(ACamera* Camera, FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	AResource* resource = Cast<AResource>(Actor);
	FResourceData resourceData;

	for (int32 i = 0; i < resource->ResourceHISM->GetInstanceCount(); i++) {
		FTransform transform;
		resource->ResourceHISM->GetInstanceTransform(i, transform);

		resourceData.HISMData.Transforms.Add(transform);

		if (Camera->Grid->AtmosphereComponent->GetFireComponent(Actor, i) != nullptr)
			resourceData.FireInstances.Add(i);
	}

	resourceData.HISMData.CustomDataValues = resource->ResourceHISM->PerInstanceSMCustomData;

	int32 workerCount = 0;
	for (FWorkerStruct worker : resource->WorkerStruct) {
		FWorkerData workerData;
		workerData.Instance = worker.Instance;

		for (ACitizen* citizen : worker.Citizens)
			workerData.CitizenNames.Add(citizen->GetName());

		resourceData.WorkersData.Add(workerData);
	}

	ActorData.dataIndex = Saves[Index].ResourceData.Add(resourceData);
}

void UDiplosimSaveGame::SaveCamera(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	ACamera* camera = Cast<ACamera>(Actor);
	Saves[Index].CameraData.ColonyName = camera->ColonyName;
	Saves[Index].CameraData.TargetLength = camera->MovementComponent->TargetLength;
	ActorData.Transform.SetRotation(camera->PController->GetControlRotation().Quaternion());

	Saves[Index].CameraData.ResourceList = camera->ResourceManager->ResourceList;

	for (const FConstructionStruct& constructionStruct : camera->ConstructionManager->Construction) {
		FConstructionData data;
		data.BuildingName = constructionStruct.Building->GetName();
		data.BuildPercentage = constructionStruct.BuildPercentage;
		data.Status = constructionStruct.Status;

		if (IsValid(constructionStruct.Builder))
			data.BuilderName = constructionStruct.Builder->GetName();

		Saves[Index].CameraData.ConstructionData.Add(data);
	}
}

void UDiplosimSaveGame::SaveCitizenManager(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	ACamera* camera = Cast<ACamera>(Actor);

	FCitizenManagerData cmData;

	for (FPersonality personality : camera->CitizenManager->Personalities) {
		FPersonalityData data;
		data.Trait = personality.Trait;

		for (ACitizen* citizen : personality.Citizens)
			data.CitizenNames.Add(citizen->GetName());

		cmData.PersonalitiesData.Add(data);
	}

	cmData.IssuePensionHour = camera->CitizenManager->IssuePensionHour;

	Saves[Index].CameraData.CitizenManagerData = cmData;
}

void UDiplosimSaveGame::SaveFactions(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	ACamera* camera = Cast<ACamera>(Actor);

	for (FFactionStruct faction : camera->ConquestManager->Factions) {
		FFactionData data;
		data.Name = faction.Name;
		data.FlagColour = faction.FlagColour;
		data.AtWar = faction.AtWar;
		data.Allies = faction.Allies;
		data.Happiness = faction.Happiness;
		data.WarFatigue = faction.WarFatigue;
		data.PartyInPower = faction.PartyInPower;
		data.LargestReligion = faction.LargestReligion;
		data.RebelCooldownTimer = faction.RebelCooldownTimer;
		data.ResearchStruct = faction.ResearchStruct;
		data.ResearchIndices = faction.ResearchIndices;
		data.PrayStruct = faction.PrayStruct;
		data.Resources = faction.Resources;
		data.AccessibleBuildLocations = faction.AccessibleBuildLocations;
		data.InaccessibleBuildLocations = faction.InaccessibleBuildLocations;
		data.RoadBuildLocations = faction.RoadBuildLocations;
		data.FailedBuild = faction.FailedBuild;

		data.BuildingClassAmount.Empty();
		for (auto& element : faction.BuildingClassAmount)
			data.BuildingClassAmount.Add(element.Value);

		// Politics
		FPoliticsData politicsData;
		for (FPartyStruct party : faction.Politics.Parties) {
			FPartyData partyData;
			partyData.Party = party.Party;
			partyData.Agreeable = party.Agreeable;
			partyData.Colour = party.Colour;

			for (auto element : party.Members)
				partyData.MembersName.Add(element.Key->GetName(), element.Value);

			if (IsValid(party.Leader))
				partyData.LeaderName = party.Leader->GetName();

			politicsData.PartiesData.Add(partyData);
		}

		for (ACitizen* citizen : faction.Politics.Representatives)
			if (IsValid(citizen))
				politicsData.RepresentativesNames.Add(citizen->GetName());

		for (ACitizen* citizen : faction.Politics.Votes.For)
			politicsData.VotesData.ForNames.Add(citizen->GetName());

		for (ACitizen* citizen : faction.Politics.Votes.Against)
			politicsData.VotesData.AgainstNames.Add(citizen->GetName());

		for (ACitizen* citizen : faction.Politics.Predictions.For)
			politicsData.PredictionsData.ForNames.Add(citizen->GetName());

		for (ACitizen* citizen : faction.Politics.Predictions.Against)
			politicsData.PredictionsData.AgainstNames.Add(citizen->GetName());

		politicsData.BribeValue = faction.Politics.BribeValue;
		politicsData.Laws = faction.Politics.Laws;
		politicsData.ProposedBills = faction.Politics.ProposedBills;

		data.PoliticsData = politicsData;

		// Police
		FPoliceData policeData;
		for (auto element : faction.Police.Arrested)
			policeData.ArrestedNames.Add(element.Key->GetName(), element.Value);

		for (FPoliceReport report : faction.Police.PoliceReports) {
			FPoliceReportData reportData;
			reportData.Type = report.Type;

			for (ACitizen* citizen : report.Wanted)
				reportData.WantedNames.Add(citizen->GetName());

			policeData.PoliceReportsData.Add(reportData);
		}

		data.PoliceData = policeData;

		// Events
		data.EventsData.Empty();
		for (FEventStruct event : faction.Events) {
			FEventData eventData;
			eventData.Type = event.Type;
			eventData.Period = event.Period;
			eventData.Day = event.Day;
			eventData.Hours = event.Hours;
			eventData.bRecurring = event.bRecurring;
			eventData.bFireFestival = event.bFireFestival;
			eventData.bStarted = event.bStarted;
			eventData.Building = event.Building;
			eventData.Location = event.Location;

			if (IsValid(event.Venue))
				eventData.VenueName = event.Venue->GetName();

			for (ACitizen* citizen : event.Whitelist)
				eventData.WhitelistNames.Add(citizen->GetName());

			for (ACitizen* citizen : event.Attendees)
				eventData.AttendeesNames.Add(citizen->GetName());

			data.EventsData.Add(eventData);
		}

		// Army
		data.ArmiesData.Empty();
		for (FArmyStruct army : faction.Armies) {
			FArmyData armyData;
			armyData.bGroup = army.bGroup;

			for (ACitizen* citizen : army.Citizens)
				armyData.CitizensNames.Add(citizen->GetName());

			if (IsValid(army.Target))
				armyData.Target = army.Target->GetName();

			data.ArmiesData.Add(armyData);
		}

		Saves[Index].CameraData.FactionData.Add(data);
	}
}

void UDiplosimSaveGame::SaveGamemode(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	ADiplosimGameModeBase* gamemode = Cast<ADiplosimGameModeBase>(Actor);
	FGamemodeData* gamemodeData = &Saves[Index].CameraData.GamemodeData;

	gamemodeData->EnemiesDataTally.Empty();
	for (FEnemiesStruct enemyData : gamemode->EnemiesData)
		gamemodeData->EnemiesDataTally.Add(enemyData.Tally);

	gamemodeData->WaveData.Empty();
	for (FWaveStruct wave : gamemode->WavesData) {
		FWaveData waveData;
		waveData.SpawnLocations = wave.SpawnLocations;

		for (FDiedToStruct diedTo : wave.DiedTo)
			waveData.DiedTo.Add(diedTo.Actor->GetName(), diedTo.Kills);

		for (TWeakObjectPtr<AActor> threat : wave.Threats)
			waveData.Threats.Add(threat->GetName());

		waveData.NumKilled = wave.NumKilled;

		gamemodeData->WaveData.Add(waveData);
	}

	for (FEnemies enemyStruct : gamemode->Enemies) {
		FEnemyData enemyData;
		enemyData.Type = enemyStruct.EnemyType;

		for (AAI* enemy : enemyStruct.Enemies)
			enemyData.EnemyNames.Add(enemy->GetName());

		gamemodeData->EnemyData.Add(enemyData);
	}

	for (AAI* snake : gamemode->Snakes)
		gamemodeData->SnakeNames.Add(snake->GetName());

	gamemodeData->CrystalOpacity = gamemode->Grid->CrystalMesh->GetCustomPrimitiveData().Data[0];
	gamemodeData->TargetOpacity = gamemode->TargetOpacity;
}

void UDiplosimSaveGame::SaveAI(ACamera* Camera, FActorSaveData& ActorData, FAIData& AIData, AActor* Actor, int32 Index)
{
	AAI* ai = Cast<AAI>(Actor);

	ADiplosimGameModeBase* gamemode = Camera->GetWorld()->GetAuthGameMode<ADiplosimGameModeBase>();
	FFactionStruct* faction = Camera->ConquestManager->GetFaction("", ai);

	AIData.Colour = ai->Colour;
	AIData.VoicePitch = ai->VoicePitch;

	AIData.bWet = ai->bWet;
	AIData.WetTime = ai->WetTime;

	AIData.bSpawn = ai->bSpawn;

	if (ai->MovementComponent->bSetPoints)
		AIData.MovementData.Points = ai->MovementComponent->TempPoints;
	else
		AIData.MovementData.Points = ai->MovementComponent->Points;

	AIData.MovementData.CurrentAnim = ai->MovementComponent->CurrentAnim;

	TTuple<UInstancedStaticMeshComponent*, int32> info = Camera->Grid->AIVisualiser->GetAIHISM(ai);
	if (!info.Key->GetInstanceTransform(info.Value, AIData.MovementData.Transform))
		AIData.MovementData.Transform = ai->MovementComponent->GetMovementTransform();

	if (IsValid(ai->MovementComponent->ActorToLookAt))
		AIData.MovementData.ActorToLookAtName = ai->MovementComponent->ActorToLookAt->GetName();

	if (IsValid(ai->AIController->MoveRequest.GetGoalActor()))
		AIData.MovementData.ActorName = ai->AIController->MoveRequest.GetGoalActor()->GetName();

	if (IsValid(ai->AIController->MoveRequest.GetLinkedPortal()))
		AIData.MovementData.LinkedPortalName = ai->AIController->MoveRequest.GetLinkedPortal()->GetName();

	if (IsValid(ai->AIController->MoveRequest.GetUltimateGoalActor()))
		AIData.MovementData.UltimateGoalName = ai->AIController->MoveRequest.GetUltimateGoalActor()->GetName();

	AIData.MovementData.Instance = ai->AIController->MoveRequest.GetGoalInstance();
	AIData.MovementData.Location = ai->AIController->MoveRequest.GetLocation();

	if (gamemode->Snakes.Contains(ai))
		AIData.SpawnLocation = Cast<AEnemy>(ai)->SpawnLocation;
	else if (faction) {
		if (faction->Citizens.Contains(ai))
			AIData.Type = "Citizen";
		else if (faction->Rebels.Contains(ai))
			AIData.Type = "Rebel";
		else
			AIData.Type = "Clone";
	}

	if (faction != nullptr)
		AIData.FactionName = faction->Name;

	FWetnessStruct wetnessStruct;
	wetnessStruct.Component = info.Key;
	wetnessStruct.Instance = info.Value;

	auto node = Camera->Grid->AtmosphereComponent->Clouds->WetnessStruct.FindNode(wetnessStruct);

	if (node == nullptr)
		return;

	FWetnessStruct& wetness = node->GetValue();

	FWetnessData wetnessData;
	wetnessData.Location = AIData.MovementData.Transform.GetLocation();
	wetnessData.Value = wetness.Value;
	wetnessData.Increment = wetness.Increment;
}

void UDiplosimSaveGame::SaveCitizen(ACamera* Camera, FActorSaveData& ActorData, FAIData& AIData, AActor* Actor, int32 Index)
{
	ACitizen* citizen = Cast<ACitizen>(Actor);

	FFactionStruct* faction = Camera->ConquestManager->GetFaction("", citizen);

	if (faction != nullptr) {
		if (faction->Rebels.Contains(citizen))
			AIData.CitizenData.bRebel = true;

		AIData.CitizenData.EnterLocation = citizen->BuildingComponent->EnterLocation;
	}

	if (IsValid(citizen->Carrying.Type)) {
		AIData.CitizenData.ResourceCarryClass = citizen->Carrying.Type->GetClass();
		AIData.CitizenData.CarryAmount = citizen->Carrying.Amount;
	}

	if (Camera->Grid->AIVisualiser->DoesCitizenHaveHat(citizen))
		AIData.CitizenData.bHat = true;

	if (citizen->BioComponent->Mother != nullptr)
		AIData.CitizenData.MothersName = citizen->BioComponent->Mother->GetName();

	if (citizen->BioComponent->Father != nullptr)
		AIData.CitizenData.FathersName = citizen->BioComponent->Father->GetName();

	if (citizen->BioComponent->Partner != nullptr)
		AIData.CitizenData.PartnersName = citizen->BioComponent->Partner->GetName();

	for (ACitizen* child : citizen->BioComponent->Children)
		AIData.CitizenData.ChildrensNames.Add(child->GetName());

	for (ACitizen* sibling : citizen->BioComponent->Siblings)
		AIData.CitizenData.SiblingsNames.Add(sibling->GetName());

	AIData.CitizenData.HoursTogetherWithPartner = citizen->BioComponent->HoursTogetherWithPartner;
	AIData.CitizenData.bMarried = citizen->BioComponent->bMarried;
	AIData.CitizenData.Sex = citizen->BioComponent->Sex;
	AIData.CitizenData.Sexuality = citizen->BioComponent->Sexuality;
	AIData.CitizenData.Age = citizen->BioComponent->Age;
	AIData.CitizenData.Name = citizen->BioComponent->Name;
	AIData.CitizenData.EducationLevel = citizen->BioComponent->EducationLevel;
	AIData.CitizenData.EducationProgress = citizen->BioComponent->EducationProgress;
	AIData.CitizenData.PaidForEducationLevel = citizen->BioComponent->PaidForEducationLevel;
	AIData.CitizenData.bAdopted = citizen->BioComponent->bAdopted;
	AIData.CitizenData.bInbred = citizen->BioComponent->bInbred;
	AIData.CitizenData.SpeedBeforeOld = citizen->BioComponent->SpeedBeforeOld;
	AIData.CitizenData.MaxHealthBeforeOld = citizen->BioComponent->MaxHealthBeforeOld;

	AIData.CitizenData.Spirituality = citizen->Spirituality;
	AIData.CitizenData.TimeOfAcquirement = citizen->BuildingComponent->TimeOfAcquirement;
	AIData.CitizenData.Balance = citizen->Balance;
	AIData.CitizenData.HoursWorked = citizen->BuildingComponent->HoursWorked;
	AIData.CitizenData.Hunger = citizen->Hunger;
	AIData.CitizenData.Energy = citizen->Energy;
	AIData.CitizenData.bGain = citizen->bGain;
	AIData.CitizenData.bHasBeenLeader = citizen->bHasBeenLeader;
	AIData.CitizenData.HealthIssues = citizen->HealthIssues;
	AIData.CitizenData.Modifiers = citizen->HappinessComponent->Modifiers;
	AIData.CitizenData.SadTimer = citizen->HappinessComponent->SadTimer;
	AIData.CitizenData.MassStatus = citizen->HappinessComponent->MassStatus;
	AIData.CitizenData.FestivalStatus = citizen->HappinessComponent->FestivalStatus;
	AIData.CitizenData.bConversing = citizen->bConversing;
	AIData.CitizenData.DecayingHappiness = citizen->HappinessComponent->DecayingHappiness;
	AIData.CitizenData.Genetics = citizen->Genetics;
	AIData.CitizenData.bSleep = citizen->bSleep;
	AIData.CitizenData.HoursSleptToday = citizen->HoursSleptToday;

	AIData.MovementData.Transform.SetScale3D(FVector(1.0f));
}

void UDiplosimSaveGame::SaveBuilding(ACamera* Camera, FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	ABuilding* building = Cast<ABuilding>(Actor);
	FBuildingData buildingData;

	if (Camera->Grid->AtmosphereComponent->GetFireComponent(Actor) != nullptr)
		buildingData.bOnFire = true;

	buildingData.FactionName = building->FactionName;
	buildingData.Capacity = building->Capacity;

	buildingData.Seed = building->SeedNum;
	buildingData.ChosenColour = building->ChosenColour;
	buildingData.Tier = building->Tier;

	TArray<UStaticMeshComponent*> components;
	building->GetComponents<UStaticMeshComponent>(components);
	components.Remove(building->BuildingMesh);

	for (UStaticMeshComponent* component : components)
		buildingData.ChildMeshRotations.Add(component->GetRelativeRotation());

	buildingData.TargetList = building->TargetList;

	buildingData.Storage = building->Storage;
	buildingData.Basket = building->Basket;

	if (building->IsA<ATrader>())
		buildingData.Orders = Cast<ATrader>(building)->Orders;
	else if (building->IsA<AStockpile>())
		buildingData.Store = Cast<AStockpile>(building)->Store;
	else if (building->IsA<AFarm>())
		buildingData.CropHeight = Cast<AFarm>(building)->CropHeight;

	double* time = building->Camera->Grid->AIVisualiser->DestructingActors.Find(building);
	if (time != nullptr)
		buildingData.DeathTime = *time;

	buildingData.bOperate = building->bOperate;

	TArray<FCapacityData> occData;

	for (FCapacityStruct capacityStruct : building->Occupied) {
		FCapacityData capData;

		if (IsValid(capacityStruct.Citizen)) {
			capData.CitizenName = capacityStruct.Citizen->GetName();

			for (ACitizen* visitor : capacityStruct.Visitors)
				capData.VisitorNames.Add(visitor->GetName());
		}

		capData.Amount = capacityStruct.Amount;
		capData.WorkHours = capacityStruct.WorkHours;
		capData.bBlocked = capacityStruct.bBlocked;

		occData.Add(capData);
	}

	buildingData.OccupiedData = occData;

	ActorData.dataIndex = Saves[Index].BuildingData.Add(buildingData);
}

void UDiplosimSaveGame::SaveProjectile(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	AProjectile* projectile = Cast<AProjectile>(Actor);
	FProjectileData projectileData;

	projectileData.OwnerName = projectile->GetOwner()->GetName();
	projectileData.Velocity = projectile->ProjectileMovementComponent->Velocity;
	projectileData.Timer = projectile->Timer;

	ActorData.dataIndex = Saves[Index].ProjectileData.Add(projectileData);
}

void UDiplosimSaveGame::SaveAISpawner(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	AAISpawner* spawner = Cast<AAISpawner>(Actor);
	FSpawnerData spawnerData;

	spawnerData.Colour = spawner->Colour;
	spawnerData.IncrementSpawned = spawner->IncrementSpawned;

	ActorData.dataIndex = Saves[Index].SpawnerData.Add(spawnerData);
}

void UDiplosimSaveGame::SaveTimers(ACamera* Camera, FActorSaveData& ActorData, AActor* Actor)
{
	for (FTimerStruct timer : Camera->TimerManager->Timers) {
		if (timer.Actor != Actor)
			continue;

		for (FTimerParameterStruct& param : timer.Parameters) {
			if (param.Object == nullptr)
				continue;

			param.ObjectName = param.Object->GetName();
			param.Object = nullptr;
		}

		timer.Actor = nullptr;
		ActorData.SavedTimers.Add(timer);
	}
}

void UDiplosimSaveGame::SaveComponents(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	FHealthData healthData;
	FAttackData attackData;

	UHealthComponent* healthComp = Actor->FindComponentByClass<UHealthComponent>();
	if (healthComp) {
		healthData.Health = healthComp->GetHealth();
		healthData.MaxHealth = healthComp->MaxHealth;
	}

	UAttackComponent* attackComp = Actor->FindComponentByClass<UAttackComponent>();
	if (attackComp) {
		if (*attackComp->ProjectileClass)
			attackData.ProjectileClass = attackComp->ProjectileClass;

		attackData.AttackTimer = attackComp->AttackTimer;
		attackData.bShowMercy = attackComp->bShowMercy;

		for (AActor* enemy : attackComp->OverlappingEnemies)
			attackData.ActorNames.Add(enemy->GetName());
	}

	if (Actor->IsA<ABuilding>()) {
		FBuildingData& buildingData = Saves[Index].BuildingData[ActorData.dataIndex];
		buildingData.HealthData = healthData;
		buildingData.AttackData = attackData;
	}
	else if (Actor->IsA<AAI>()) {
		FAIData& aiData = Saves[Index].AIData[ActorData.dataIndex];
		aiData.HealthData = healthData;
		aiData.AttackData = attackData;
	}
}

//
// Loading
//
void UDiplosimSaveGame::LoadGame(ACamera* Camera, int32 Index)
{
	ADiplosimGameModeBase* gamemode = Camera->GetWorld()->GetAuthGameMode<ADiplosimGameModeBase>();

	TArray<AActor*> foundActors;
	TArray<UClass*> classes = { AAI::StaticClass(), AEggBasket::StaticClass(), ABuilding::StaticClass(), AAISpawner::StaticClass(), AProjectile::StaticClass() };

	for (UClass* clss : classes) {
		UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), clss, foundActors);

		for (AActor* a : foundActors)
			a->Destroy();
	}

	TMap<FString, FActorSaveData*> aiToName; 
	TArray<FWetnessData> wetnessData;

	Camera->ClearInfoDisplay();

	for (FActorSaveData& actorData : Saves[Index].SavedActors) {
		AActor* actor = nullptr;

		UGameplayStatics::GetAllActorsOfClass(Camera->GetWorld(), actorData.Class, foundActors);

		if (foundActors.Num() == 1 && (foundActors[0]->IsA<ACamera>() || foundActors[0]->IsA<AGrid>() || foundActors[0]->IsA<AResource>() || foundActors[0]->IsA<ADiplosimGameModeBase>())) {
			actor = foundActors[0];

			if (actorData.Transform.GetLocation() != actor->GetActorLocation())
				actor->SetActorTransform(actorData.Transform);
		}
		else {
			FActorSpawnParameters params;
			params.bNoFail = true;

			actor = Camera->GetWorld()->SpawnActor<AActor>(actorData.Class, actorData.Transform, params);
		}

		if (actor->IsA<AGrid>())
			LoadWorld(Saves[Index].WorldData, actor, wetnessData);
		else if (actor->IsA<AResource>())
			LoadResource(Camera, Saves[Index].ResourceData[actorData.dataIndex], actor);
		else if (actor->IsA<ACamera>()) {
			LoadCamera(actorData, Saves[Index].CameraData, actor);

			LoadFactions(actorData, Saves[Index].CameraData, actor);
		}
		else if (actor->IsA<ADiplosimGameModeBase>())
			LoadGamemode(actorData, Saves[Index].CameraData.GamemodeData, actor);
		else if (actor->IsA<AAI>()) {
			LoadAI(Camera, gamemode, actorData, Saves[Index].AIData[actorData.dataIndex], Saves[Index].CameraData.GamemodeData, Saves[Index].WorldData, actor, aiToName);

			if (actor->IsA<ACitizen>())
				LoadCitizen(Camera, actorData, Saves[Index].AIData[actorData.dataIndex], Saves[Index].CameraData, actor);
		}
		else if (actor->IsA<ABuilding>())
			LoadBuilding(Camera, actorData, Saves[Index].BuildingData[actorData.dataIndex], Saves[Index].CameraData.ConstructionData, actor, aiToName, Index);
		else if (actor->IsA<AProjectile>())
			LoadProjectile(Saves[Index].ProjectileData[actorData.dataIndex], actor);
		else if (actor->IsA<AAISpawner>())
			LoadAISpawner(Saves[Index].SpawnerData[actorData.dataIndex], actor);

		LoadComponents(actorData, actor, Index);

		actorData.Actor = actor;
	}

	for (FActorSaveData actorData : Saves[Index].SavedActors) {
		LoadTimers(Camera, Index, actorData, Saves[Index].SavedActors);

		for (FActorSaveData savedData : Saves[Index].SavedActors) {
			LoadOverlappingEnemies(Camera, actorData, actorData.Actor, savedData, Index);

			InitialiseObjects(Camera, gamemode, actorData, savedData, Index);
		}
	}

	FFactionStruct* faction = nullptr;
	for (FFactionStruct &f : Camera->ConquestManager->Factions) {
		if (f.Name == Camera->ColonyName)
			faction = &f;

		for (FPartyStruct& party : f.Politics.Parties)
			Camera->UpdateCitizenInfoDisplay(EInfoUpdate::Party, { TTuple<FString, int32>(party.Party, party.Members.Num()) }, IsValid(party.Leader) ? party.Leader->BioComponent->Name : "");

		for (FReligionStruct& religion : Camera->CitizenManager->Religions)
			Camera->UpdateCitizenInfoDisplay(EInfoUpdate::Religion, { TTuple<FString, int32>(religion.Faith, Camera->CitizenManager->GetCitizensOfReligion(f.Name, religion.Faith).Num()) });

		for (FPersonality& personality : Camera->CitizenManager->Personalities)
			Camera->UpdateCitizenInfoDisplay(EInfoUpdate::Personality, { TTuple<FString, int32>(personality.Trait, personality.Citizens.Num()) });
	}

	if (faction->Parliament != nullptr) {
		Camera->DisplayLaws();
		Camera->RefreshRepresentatives();
		Camera->DisplayNewBill();
	}

	float magnitude = Camera->Grid->AtmosphereComponent->NaturalDisasterComponent->VolcanoMagnitude;
	if (magnitude > 0.0f)
		Camera->Grid->AtmosphereComponent->NaturalDisasterComponent->GenerateVolcano(magnitude);

	for (const FWetnessData& wetData : wetnessData)
		Camera->Grid->AtmosphereComponent->Clouds->RainCollisionHandler(wetData.Location, wetData.Value, wetData.Increment);
}

void UDiplosimSaveGame::LoadWorld(FWorldSaveData WorldData, AActor* Actor, TArray<FWetnessData>& WetnessData)
{
	AGrid* grid = Cast<AGrid>(Actor);
	grid->Clear();

	grid->GetWorld()->TimeSeconds = WorldData.WorldTimer;

	grid->Size = WorldData.Size;
	grid->Chunks = WorldData.Chunks;

	grid->Camera->Stream = WorldData.Stream;

	grid->LavaSpawnLocations = WorldData.LavaSpawnLocations;
	grid->WaterfallSpawnLocations = WorldData.WaterfallSpawnLocations;
	grid->WaterfallRotations = WorldData.WaterfallRotations;

	grid->SetMapBounds();
	grid->InitialiseStorage();
	auto bound = grid->GetMapBounds();

	for (const FTileData& t : Tiles) {
		FTileStruct* tile = &grid->Storage[t.X + (bound / 2)][t.Y + (bound / 2)];
		tile->Level = t.Level;
		tile->Fertility = t.Fertility;
		tile->X = t.X;
		tile->Y = t.Y;
		tile->Rotation = t.Rotation;
		tile->bRamp = t.bRamp;
		tile->bRiver = t.bRiver;
		tile->bEdge = t.bEdge;
		tile->bMineral = t.bMineral;
		tile->bUnique = t.bUnique;
	}

	TArray<UHierarchicalInstancedStaticMeshComponent*> hisms = { grid->HISMFlatGround, grid->HISMGround, grid->HISMLava, grid->HISMRampGround, grid->HISMRiver };

	for (UHierarchicalInstancedStaticMeshComponent* hism : hisms) {
		FHISMData data;
		data.Name = hism->GetName();

		int32 index = WorldData.HISMData.Find(data);
		TArray<FTransform> transforms = WorldData.HISMData[index].Transforms;

		TArray<int32> instances = hism->AddInstances(transforms, true, true, true);
		hism->PerInstanceSMCustomData = WorldData.HISMData[index].CustomDataValues;
		hism->BuildTreeIfOutdated(false, true);

		for (int32 inst : instances) {
			if (!hism->IsValidInstance(inst))
				continue;

			FTransform transform;
			hism->GetInstanceTransform(inst, transform);

			FTileStruct* tile = grid->GetTileFromLocation(transform.GetLocation());
			tile->Instance = inst;
		}
	}

	grid->AtmosphereComponent->Calendar = WorldData.AtmosphereData.Calendar;
	grid->AtmosphereComponent->WindRotation = WorldData.AtmosphereData.WindRotation;
	grid->AtmosphereComponent->WindSpeed = WorldData.AtmosphereData.WindSpeed;
	grid->AtmosphereComponent->TargetWindSpeed = WorldData.AtmosphereData.TargetWindSpeed;
	grid->AtmosphereComponent->Sun->SetRelativeRotation(WorldData.AtmosphereData.SunRotation);
	grid->AtmosphereComponent->Moon->SetRelativeRotation(WorldData.AtmosphereData.MoonRotation);

	grid->AtmosphereComponent->NaturalDisasterComponent->DisasterChance = WorldData.NaturalDisasterData.DisasterChance;
	grid->AtmosphereComponent->NaturalDisasterComponent->Frequency = WorldData.NaturalDisasterData.Frequency;
	grid->AtmosphereComponent->NaturalDisasterComponent->Intensity = WorldData.NaturalDisasterData.Intensity;
	grid->AtmosphereComponent->NaturalDisasterComponent->bRedSun = WorldData.NaturalDisasterData.bRedSun;
	grid->AtmosphereComponent->NaturalDisasterComponent->VolcanoMagnitude = WorldData.NaturalDisasterData.VolcanoMagnitude;

	if (grid->AtmosphereComponent->NaturalDisasterComponent->bRedSun)
		grid->AtmosphereComponent->NaturalDisasterComponent->AlterSunGradually(0.15f, -1.00f);

	WetnessData = WorldData.CloudsData.WetnessData;

	for (FCloudData data : WorldData.CloudsData.CloudData) {
		FCloudStruct cloudStruct = grid->AtmosphereComponent->Clouds->CreateCloud(data.Transform, data.bPrecipitation ? 100 : 0, true, data.HISMData.Transforms, data.Intensity);
		cloudStruct.Distance = data.Distance;
		cloudStruct.bHide = data.bHide;
		cloudStruct.lightningFrequency = data.lightningFrequency;
		cloudStruct.lightningTimer = data.lightningTimer;

		cloudStruct.HISMCloud->SetCustomPrimitiveDataFloat(0, data.Opacity);
		
		grid->AtmosphereComponent->Clouds->Clouds.Add(cloudStruct);
	}

	grid->Birds.Empty();

	grid->SetupEnvironment(true);
	grid->AIVisualiser->ResetToDefaultValues();
}

void UDiplosimSaveGame::LoadResource(ACamera* Camera, FResourceData& ResourceData, AActor* Actor)
{
	AResource* resource = Cast<AResource>(Actor);

	resource->ResourceHISM->ClearInstances();
	resource->ResourceHISM->AddInstances(ResourceData.HISMData.Transforms, false, true, true);
	resource->ResourceHISM->PerInstanceSMCustomData = ResourceData.HISMData.CustomDataValues;
	resource->ResourceHISM->SetCustomDataValue(0, 0, ResourceData.HISMData.CustomDataValues[0]);

	resource->WorkerStruct.Empty();
	for (FWorkerData workerData : ResourceData.WorkersData) {
		FWorkerStruct workerStruct;
		workerStruct.Instance = workerData.Instance;

		resource->WorkerStruct.Add(workerStruct);
	}

	for (int32 instance : ResourceData.FireInstances)
		Camera->Grid->AtmosphereComponent->SetOnFire(Actor, instance, true);
}

void UDiplosimSaveGame::LoadCamera(FActorSaveData& ActorData, FCameraData& CameraData, AActor* Actor)
{
	ACamera* camera = Cast<ACamera>(Actor);
	camera->ColonyName = CameraData.ColonyName;

	camera->Start = false;
	camera->Cancel();

	camera->ClearPopupUI();
	camera->SetInteractStatus(camera, false);

	camera->MovementComponent->TargetLength = CameraData.TargetLength;
	camera->PController->SetControlRotation(ActorData.Transform.GetRotation().Rotator());
	camera->MovementComponent->MovementLocation = ActorData.Transform.GetLocation();
	camera->MovementComponent->MovementLocation.Z = 800.0f;

	camera->ResourceManager->ResourceList = CameraData.ResourceList;

	camera->ConstructionManager->Construction.Empty();

	camera->CitizenManager->IssuePensionHour = CameraData.CitizenManagerData.IssuePensionHour;

	for (FPersonality& personality : camera->CitizenManager->Personalities)
		personality.Citizens.Empty();

	camera->BuildComponent->RemoveBuilding();
}

void UDiplosimSaveGame::LoadFactions(FActorSaveData& ActorData, FCameraData& CameraData, AActor* Actor)
{
	ACamera* camera = Cast<ACamera>(Actor);

	for (FFactionStruct faction : camera->ConquestManager->Factions)
		for (int32 i = faction.Armies.Num() - 1; i > -1; i--)
			camera->ArmyManager->DestroyArmy(faction.Name, i);

	camera->ConquestManager->Factions.Empty();
	for (FFactionData data : CameraData.FactionData) {
		FFactionStruct faction;
		faction.Name = data.Name;
		faction.FlagColour = data.FlagColour;
		faction.AtWar = data.AtWar;
		faction.Allies = data.Allies;
		faction.Happiness = data.Happiness;
		faction.WarFatigue = data.WarFatigue;
		faction.PartyInPower = data.PartyInPower;
		faction.LargestReligion = data.LargestReligion;
		faction.RebelCooldownTimer = data.RebelCooldownTimer;
		faction.ResearchStruct = data.ResearchStruct;
		faction.ResearchIndices = data.ResearchIndices;
		faction.PrayStruct = data.PrayStruct;
		faction.Resources = data.Resources;
		faction.AccessibleBuildLocations = data.AccessibleBuildLocations;
		faction.InaccessibleBuildLocations = data.InaccessibleBuildLocations;
		faction.RoadBuildLocations = data.RoadBuildLocations;
		faction.FailedBuild = data.FailedBuild;

		for (int32 i = 0; i < camera->ConquestManager->BuildingClassDefaultAmount.Num(); i++)
			faction.BuildingClassAmount.Add(camera->ConquestManager->BuildingClassDefaultAmount[i], data.BuildingClassAmount[i]);
		
		// Politics
		for (FPartyData partyData : data.PoliticsData.PartiesData) {
			FPartyStruct party;

			party.Party = partyData.Party;
			party.Agreeable = partyData.Agreeable;
			party.Colour = partyData.Colour;

			faction.Politics.Parties.Add(party);
		}

		faction.Politics.BribeValue = data.PoliticsData.BribeValue;
		faction.Politics.Laws = data.PoliticsData.Laws;
		faction.Politics.ProposedBills = data.PoliticsData.ProposedBills;
		faction.Politics.Representatives.Init(nullptr, data.PoliticsData.RepresentativesNames.Num());

		// Police
		for (FPoliceReportData reportData : data.PoliceData.PoliceReportsData) {
			FPoliceReport report;
			report.Type = reportData.Type;

			faction.Police.PoliceReports.Add(report);
		}

		// Events
		for (FEventData eventData : data.EventsData) {
			FEventStruct event;
			event.Type = eventData.Type;
			event.Period = eventData.Period;
			event.Day = eventData.Day;
			event.Hours = eventData.Hours;
			event.bRecurring = eventData.bRecurring;
			event.bFireFestival = eventData.bFireFestival;
			event.bStarted = eventData.bStarted;
			event.Building = eventData.Building;
			event.Location = eventData.Location;

			faction.Events.Add(event);
		}

		camera->ConquestManager->Factions.Add(faction);

		if (faction.Name == camera->ColonyName && !data.EventsData.IsEmpty())
			camera->UpdateEventInfoDisplay();

		// Army
		for (FArmyData armyData : data.ArmiesData)
			camera->ArmyManager->CreateArmy(data.Name, {}, armyData.bGroup, true);
	}
}

void UDiplosimSaveGame::LoadGamemode(FActorSaveData& ActorData, FGamemodeData& GamemodeData, AActor* Actor)
{
	ADiplosimGameModeBase* gamemode = Cast<ADiplosimGameModeBase>(Actor);

	for (int32 i = 0; i < GamemodeData.EnemiesDataTally.Num(); i++)
		gamemode->EnemiesData[i].Tally = GamemodeData.EnemiesDataTally[i];

	for (FEnemies& enemyStruct : gamemode->Enemies)
		enemyStruct.Enemies.Empty();

	gamemode->SnakeSpawners.Empty();
	gamemode->Snakes.Empty();

	gamemode->WavesData.Empty();
	for (FWaveData waveData : GamemodeData.WaveData) {
		FWaveStruct wave;
		wave.SpawnLocations = waveData.SpawnLocations;

		for (auto element : waveData.DiedTo) {
			FDiedToStruct diedTo;
			diedTo.Kills = element.Value;

			wave.DiedTo.Add(diedTo);
		}

		wave.NumKilled = waveData.NumKilled;

		gamemode->WavesData.Add(wave);
	}

	gamemode->Grid->CrystalMesh->SetCustomPrimitiveDataFloat(0, GamemodeData.CrystalOpacity);
	gamemode->TargetOpacity = GamemodeData.TargetOpacity;

	if (GamemodeData.CrystalOpacity != gamemode->TargetOpacity)
		gamemode->SetActorTickEnabled(true);
}

void UDiplosimSaveGame::LoadAI(ACamera* Camera, ADiplosimGameModeBase* Gamemode, FActorSaveData& ActorData, FAIData& AIData, FGamemodeData& GamemodeData, FWorldSaveData& WorldData, AActor* Actor, TMap<FString, FActorSaveData*>& AIToName)
{
	AAI* ai = Cast<AAI>(Actor);
	AIToName.Add(ActorData.Name, &ActorData);
	
	ai->MovementComponent->Transform = AIData.MovementData.Transform;
	ai->Colour = AIData.Colour;
	ai->VoicePitch = AIData.VoicePitch;

	ai->bWet = AIData.bWet;
	ai->WetTime = AIData.WetTime;

	ai->bSpawn = AIData.bSpawn;

	ai->AIController->MoveRequest.SetLocation(AIData.MovementData.Location);
	ai->AIController->MoveRequest.SetGoalInstance(AIData.MovementData.Instance);

	ai->MovementComponent->Points = AIData.MovementData.Points;
	ai->MovementComponent->CurrentAnim = AIData.MovementData.CurrentAnim;
	ai->MovementComponent->LastUpdatedTime = Camera->GetWorld()->GetTimeSeconds();

	if (GamemodeData.SnakeNames.Contains(ActorData.Name))
		Gamemode->Snakes.Add(ai);
	else if (Actor->IsA<AEnemy>()) {
		for (FEnemyData data : GamemodeData.EnemyData) {
			if (!data.EnemyNames.Contains(ActorData.Name))
				continue;

			for (FEnemies& enemyStruct : Gamemode->Enemies) {
				if (enemyStruct.EnemyType != data.Type)
					continue;

				enemyStruct.Enemies.Add(ai);
				break;
			}

			break;
		}
	}
	else if (WorldData.BirdNames.Contains(ActorData.Name))
		Camera->Grid->Birds.Add(ai);
	else {
		FFactionStruct* faction = Camera->ConquestManager->GetFaction(AIData.FactionName);
		if (AIData.Type == "Citizen")
			faction->Citizens.Add(Cast<ACitizen>(ai));
		else if (AIData.Type == "Rebel")
			faction->Rebels.Add(Cast<ACitizen>(ai));
		else
			faction->Clones.Add(ai);
	}
}

void UDiplosimSaveGame::LoadCitizen(ACamera* Camera, FActorSaveData& ActorData, FAIData& AIData, FCameraData& CameraData, AActor* Actor)
{
	ACitizen* citizen = Cast<ACitizen>(Actor);

	if (IsValid(AIData.CitizenData.ResourceCarryClass)) {
		citizen->Carrying.Type = Cast<AResource>(AIData.CitizenData.ResourceCarryClass->GetDefaultObject());
		citizen->Carrying.Amount = AIData.CitizenData.CarryAmount;
	}

	citizen->BioComponent->HoursTogetherWithPartner = AIData.CitizenData.HoursTogetherWithPartner;
	citizen->BioComponent->bMarried = AIData.CitizenData.bMarried;
	citizen->BioComponent->Sex = AIData.CitizenData.Sex;
	citizen->BioComponent->Sexuality = AIData.CitizenData.Sexuality;
	citizen->BioComponent->Age = AIData.CitizenData.Age;
	citizen->BioComponent->Name = AIData.CitizenData.Name;
	citizen->BioComponent->EducationLevel = AIData.CitizenData.EducationLevel;
	citizen->BioComponent->EducationProgress = AIData.CitizenData.EducationProgress;
	citizen->BioComponent->PaidForEducationLevel = AIData.CitizenData.PaidForEducationLevel;
	citizen->BioComponent->bAdopted = AIData.CitizenData.bAdopted;
	citizen->BioComponent->bInbred = AIData.CitizenData.bInbred;
	citizen->BioComponent->SpeedBeforeOld = AIData.CitizenData.SpeedBeforeOld;
	citizen->BioComponent->MaxHealthBeforeOld = AIData.CitizenData.MaxHealthBeforeOld;

	citizen->Spirituality = AIData.CitizenData.Spirituality;
	citizen->BuildingComponent->TimeOfAcquirement = AIData.CitizenData.TimeOfAcquirement;
	citizen->Balance = AIData.CitizenData.Balance;
	citizen->BuildingComponent->HoursWorked = AIData.CitizenData.HoursWorked;
	citizen->Hunger = AIData.CitizenData.Hunger;
	citizen->Energy = AIData.CitizenData.Energy;
	citizen->bGain = AIData.CitizenData.bGain;
	citizen->bHasBeenLeader = AIData.CitizenData.bHasBeenLeader;
	citizen->HealthIssues = AIData.CitizenData.HealthIssues;
	citizen->HappinessComponent->Modifiers = AIData.CitizenData.Modifiers;
	citizen->HappinessComponent->SadTimer = AIData.CitizenData.SadTimer;
	citizen->HappinessComponent->MassStatus = AIData.CitizenData.MassStatus;
	citizen->HappinessComponent->FestivalStatus = AIData.CitizenData.FestivalStatus;
	citizen->HappinessComponent->DecayingHappiness = AIData.CitizenData.DecayingHappiness;
	citizen->Genetics = AIData.CitizenData.Genetics;
	citizen->bSleep = AIData.CitizenData.bSleep;
	citizen->HoursSleptToday = AIData.CitizenData.HoursSleptToday;

	for (FGeneticsStruct& genetic : citizen->Genetics)
		citizen->ApplyGeneticAffect(genetic);

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(AIData.FactionName);
	for (FFactionData factionData : CameraData.FactionData) {
		if (factionData.Name != AIData.FactionName || !factionData.PoliticsData.RepresentativesNames.Contains(ActorData.Name))
			continue;

		int32 index = factionData.PoliticsData.RepresentativesNames.Find(ActorData.Name);
		faction->Politics.Representatives[index] = citizen;

		if (factionData.PoliticsData.VotesData.ForNames.Contains(ActorData.Name))
			faction->Politics.Votes.For.Add(citizen);
		else if (factionData.PoliticsData.VotesData.AgainstNames.Contains(ActorData.Name))
			faction->Politics.Votes.Against.Add(citizen);
		else if (factionData.PoliticsData.PredictionsData.ForNames.Contains(ActorData.Name))
			faction->Politics.Predictions.For.Add(citizen);
		else if (factionData.PoliticsData.PredictionsData.AgainstNames.Contains(ActorData.Name))
			faction->Politics.Predictions.Against.Add(citizen);

		break;
	}
}

void UDiplosimSaveGame::LoadBuilding(ACamera* Camera, FActorSaveData& ActorData, FBuildingData& BuildingData, TArray<FConstructionData>& ConstructionData, AActor* Actor, TMap<FString, FActorSaveData*>& AIToName, int32 Index)
{
	ABuilding* building = Cast<ABuilding>(Actor);

	building->ToggleDecalComponentVisibility(false);
	building->BuildingMesh->SetCanEverAffectNavigation(true);
	building->BuildingMesh->bReceivesDecals = true;

	building->FactionName = BuildingData.FactionName;

	if (BuildingData.bOnFire)
		Camera->Grid->AtmosphereComponent->SetOnFire(Actor, INDEX_NONE, true);

	if (building->IsA<ATrader>())
		Cast<ATrader>(building)->Orders = BuildingData.Orders;
	else if (building->IsA<AStockpile>())
		Cast<AStockpile>(building)->Store = BuildingData.Store;
	else if (building->IsA<AFarm>())
		Cast<AFarm>(building)->CropHeight = BuildingData.CropHeight;

	building->SeedNum = BuildingData.Seed;
	building->SetTier(BuildingData.Tier);

	if (building->IsA<ARoad>()) {
		ARoad* road = Cast<ARoad>(building);
		road->HISMRoad->SetRelativeRotation(FRotator(0.0f, -ActorData.Transform.GetRotation().Rotator().Yaw, 0.0f));

		road->RegenerateMesh(true);
	}

	TArray<UStaticMeshComponent*> components;
	building->GetComponents<UStaticMeshComponent>(components);
	components.Remove(building->BuildingMesh);

	for (int32 i = 0; i < components.Num(); i++)
		if (BuildingData.ChildMeshRotations.Num() - 1 > i)
			components[i]->SetRelativeRotation(BuildingData.ChildMeshRotations[i]);

	bool bBuilt = true;
	for (FConstructionData constructionData : ConstructionData) {
		if (constructionData.BuildingName != ActorData.Name)
			continue;

		FConstructionStruct constructionStruct;
		constructionStruct.Status = constructionData.Status;
		constructionStruct.BuildPercentage = constructionData.BuildPercentage;
		constructionStruct.Building = building;

		if (constructionStruct.Status == EBuildStatus::Construction) {
			constructionStruct.Building->SetConstructionMesh();

			bBuilt = false;
		}

		Camera->ConstructionManager->Construction.Add(constructionStruct);

		break;
	}

	if (building->bConstant && !Camera->ConstructionManager->IsBeingConstructed(building, nullptr))
		building->ParticleComponent->Activate();

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(building->FactionName);
	if (faction != nullptr) {
		if (bBuilt) {
			faction->Buildings.Add(building);

			if (building->IsA<ASpecial>())
				building->BuildingMesh->SetStaticMesh(Cast<ASpecial>(building)->ReplacementMesh);
		}

		if (building->IsA<ABroch>())
			faction->EggTimer = Cast<ABroch>(building);
		else if (building->IsA<AParliament>())
			faction->Parliament = Cast<AParliament>(building);
	}

	building->Capacity = BuildingData.Capacity;
	building->StoreSocketLocations();

	FLinearColor colour = BuildingData.ChosenColour;
	building->SetBuildingColour(colour.R, colour.G, colour.B);

	building->TargetList = BuildingData.TargetList;

	building->Storage = BuildingData.Storage;
	building->Basket = BuildingData.Basket;

	if (BuildingData.DeathTime != 0.0f)
		building->Camera->Grid->AIVisualiser->DestructingActors.Add(building, BuildingData.DeathTime);

	building->bOperate = BuildingData.bOperate;

	building->Occupied.Empty();
	for (FCapacityData data : BuildingData.OccupiedData) {
		FCapacityStruct capacityStruct;

		if (data.CitizenName != "") {
			FActorSaveData* actorData = *AIToName.Find(data.CitizenName);

			capacityStruct.Citizen = Cast<ACitizen>(actorData->Actor);
			Camera->SaveGameComponent->SetupCitizenBuilding(ActorData.Name, building, actorData, Saves[Index].AIData[actorData->dataIndex], false);

			for (FString name : data.VisitorNames) {
				FActorSaveData* visitorData = *AIToName.Find(name);

				capacityStruct.Visitors.Add(Cast<ACitizen>(visitorData->Actor));
				Camera->SaveGameComponent->SetupCitizenBuilding(ActorData.Name, building, visitorData, Saves[Index].AIData[visitorData->dataIndex], true);
			}
		}

		capacityStruct.Amount = data.Amount;
		capacityStruct.WorkHours = data.WorkHours;
		capacityStruct.bBlocked = data.bBlocked;

		building->Occupied.Add(capacityStruct);
	}

	if (Camera->ColonyName == building->FactionName)
		Camera->UpdateBuildingInfoDisplay(building, true);
}

void UDiplosimSaveGame::LoadProjectile(FProjectileData& ProjectileData, AActor* Actor)
{
	AProjectile* projectile = Cast<AProjectile>(Actor);
	projectile->ProjectileMovementComponent->Velocity = ProjectileData.Velocity;
	projectile->Timer = ProjectileData.Timer;
}

void UDiplosimSaveGame::LoadAISpawner(FSpawnerData& SpawnerData, AActor* Actor)
{
	AAISpawner* spawner = Cast<AAISpawner>(Actor);

	spawner->Colour = SpawnerData.Colour;
	spawner->IncrementSpawned = SpawnerData.IncrementSpawned;
}

void UDiplosimSaveGame::LoadComponents(FActorSaveData& ActorData, AActor* Actor, int32 Index)
{
	FHealthData healthData;
	FAttackData attackData;

	if (Actor->IsA<ABuilding>()) {
		healthData = Saves[Index].BuildingData[ActorData.dataIndex].HealthData;
		attackData = Saves[Index].BuildingData[ActorData.dataIndex].AttackData;
	}
	else if (Actor->IsA<AAI>()) {
		healthData = Saves[Index].AIData[ActorData.dataIndex].HealthData;
		attackData = Saves[Index].AIData[ActorData.dataIndex].AttackData;
	}
	else
		return;

	UHealthComponent* healthComp = Actor->FindComponentByClass<UHealthComponent>();
	if (healthComp) {
		healthComp->Health = healthData.Health;
		healthComp->MaxHealth = healthData.MaxHealth;

		if (healthComp->Health == 0) {
			if (!(Actor->IsA<ABuilding>() && Cast<ABuilding>(Actor)->FactionName == ""))
				healthComp->Death(nullptr, true);
			else
				Cast<ABuilding>(Actor)->ParticleComponent->Deactivate();
		}
	}

	UAttackComponent* attackComp = Actor->FindComponentByClass<UAttackComponent>();
	if (attackComp) {
		attackComp->ProjectileClass = attackData.ProjectileClass;
		attackComp->AttackTimer = attackData.AttackTimer;
		attackComp->bShowMercy = attackData.bShowMercy;

		if (!attackComp->OverlappingEnemies.IsEmpty())
			attackComp->SetComponentTickEnabled(true);
	}
}

void UDiplosimSaveGame::LoadOverlappingEnemies(ACamera* Camera, FActorSaveData& ActorData, AActor* Actor, FActorSaveData SavedData, int32 Index)
{
	FAttackData attackData;

	if (Actor->IsA<ABuilding>())
		attackData = Saves[Index].BuildingData[ActorData.dataIndex].AttackData;
	else if (Actor->IsA<AAI>())
		attackData = Saves[Index].AIData[ActorData.dataIndex].AttackData;
	else 
		return;

	if (!attackData.ActorNames.Contains(SavedData.Name))
		return;

	UAttackComponent* attackComp = Actor->FindComponentByClass<UAttackComponent>();
	attackComp->OverlappingEnemies.Add(SavedData.Actor);
}

void UDiplosimSaveGame::LoadTimers(ACamera* Camera, int32 Index, FActorSaveData& ActorData, TArray<FActorSaveData> SavedData)
{
	for (FTimerStruct timer : ActorData.SavedTimers) {
		timer.Actor = ActorData.Actor;

		for (FTimerParameterStruct& params : timer.Parameters) {
			if (params.ObjectName == "")
				continue;

			for (FActorSaveData data : SavedData) {
				if (params.ObjectName.StartsWith("BP_")) {
					if (data.Name != params.ObjectName)
						continue;

					params.Object = data.Actor;
				}
				else {
					UAttackComponent* attackComponent = data.Actor->FindComponentByClass<UAttackComponent>();

					if (attackComponent && data.Name != attackComponent->OnHitSound->GetName())
						params.Object = attackComponent->OnHitSound;
					else {
						TArray<UActorComponent*>components;
						data.Actor->GetComponents(components);

						for (UActorComponent* component : components) {
							if (params.ObjectName != component->GetName())
								continue;

							params.Object = component;

							break;
						}
					}
				}

				if (IsValid(params.Object))
					break;
			}
		}

		if (timer.ID == "RemoveDamageOverlay")
			timer.Actor->FindComponentByClass<UHealthComponent>()->ApplyDamageOverlay(true);

		Camera->TimerManager->Timers.AddTail(timer);
	}
}

void UDiplosimSaveGame::InitialiseObjects(ACamera* Camera, ADiplosimGameModeBase* Gamemode, FActorSaveData& ActorData, FActorSaveData SavedData, int32 Index)
{
	if (ActorData.Actor->IsA<AProjectile>()) {
		if (SavedData.Name == Saves[Index].ProjectileData[ActorData.dataIndex].OwnerName) {
			AProjectile* projectile = Cast<AProjectile>(ActorData.Actor);

			projectile->SetOwnerAndColour(SavedData.Actor);
			projectile->SpawnNiagaraSystems(true);
		}
	}
	else if (ActorData.Actor->IsA<AAI>()) {
		InitialiseAI(Camera, ActorData, Saves[Index].AIData[ActorData.dataIndex], SavedData);

		if (ActorData.Actor->IsA<ACitizen>())
			InitialiseCitizen(Camera, ActorData, Saves[Index].AIData[ActorData.dataIndex], SavedData);
	}
	else if (ActorData.Actor->IsA<ACamera>()) {
		ACamera* camera = Cast<ACamera>(ActorData.Actor);

		InitialiseConstructionManager(camera, ActorData, SavedData, Index);

		InitialiseCitizenManager(camera, ActorData, SavedData, Index);

		InitialiseFactions(camera, ActorData, SavedData, Index);

		InitialiseGamemode(camera, Gamemode, ActorData, SavedData, Index);
	}
	else if (ActorData.Actor->IsA<AResource>()) {
		InitialiseResources(Camera, ActorData, Saves[Index].ResourceData[ActorData.dataIndex], SavedData);
	}

	for (const FCameraShakeData shakeData : ActorData.Shakes)
		for (const FCameraShakeComponentData& componentData: shakeData.CameraShakeComponentData)
			Camera->CameraShakeManager->CreateCameraShake(shakeData.ID, ActorData.Actor, componentData.Class, componentData.Location, shakeData.bFollowLocation, componentData.InnerRadius, componentData.OuterRadius, 1.0f, shakeData.Time);

	for (const FAmbientSoundData soundData : ActorData.Sounds)
		for (const FAudioComponentData& componentData : soundData.AmbientSoundComponentData)
			Camera->AudioManager->PlayAmbientSound(soundData.ID, ActorData.Actor, componentData.Class, componentData.Location, soundData.bFollowLocation, soundData.bLoop, componentData.Pitch, soundData.Time);

	for (auto& element : Saves[Index].WorldData.AtmosphereData.WaterClasses)
		if (element.Value == ActorData.Name)
			Camera->Grid->AtmosphereComponent->CreateWaterComponent(element.Key, ActorData.Actor);
}

void UDiplosimSaveGame::InitialiseAI(ACamera* Camera, FActorSaveData& ActorData, FAIData& AIData, FActorSaveData SavedData)
{
	AAI* ai = Cast<AAI>(ActorData.Actor);
	FAIMovementData movementData = AIData.MovementData;

	if (SavedData.Name == movementData.ActorToLookAtName)
		ai->MovementComponent->ActorToLookAt = SavedData.Actor;

	if (SavedData.Name == movementData.ActorName)
		ai->AIController->MoveRequest.Actor = SavedData.Actor;

	if (SavedData.Name == movementData.LinkedPortalName)
		ai->AIController->MoveRequest.LinkedPortal = SavedData.Actor;

	if (SavedData.Name == movementData.UltimateGoalName)
		ai->AIController->MoveRequest.UltimateGoal = SavedData.Actor;
}

void UDiplosimSaveGame::InitialiseCitizen(ACamera* Camera, FActorSaveData& ActorData, FAIData& AIData, FActorSaveData SavedData)
{
	ACitizen* citizen = Cast<ACitizen>(ActorData.Actor);
	FCitizenData citizenData = AIData.CitizenData;

	if (SavedData.Name == citizenData.MothersName)
		citizen->BioComponent->Mother = Cast<ACitizen>(SavedData.Actor);

	if (SavedData.Name == citizenData.FathersName)
		citizen->BioComponent->Father = Cast<ACitizen>(SavedData.Actor);

	if (SavedData.Name == citizenData.PartnersName)
		citizen->BioComponent->Partner = Cast<ACitizen>(SavedData.Actor);

	if (citizenData.ChildrensNames.Contains(SavedData.Name))
		citizen->BioComponent->Children.Add(Cast<ACitizen>(SavedData.Actor));

	if (citizenData.SiblingsNames.Contains(SavedData.Name))
		citizen->BioComponent->Siblings.Add(Cast<ACitizen>(SavedData.Actor));

	if (citizenData.bHat && citizen->BuildingComponent->Employment == SavedData.Actor)
		Camera->Grid->AIVisualiser->AddCitizenToHISMHat(citizen, citizen->BuildingComponent->Employment->WorkHat);

	if (SavedData.Name == AIData.MovementData.ActorName && AIData.CitizenData.EnterLocation != FVector::Zero()) {
		Cast<ABuilding>(SavedData.Actor)->Enter(citizen);
		citizen->BuildingComponent->EnterLocation = AIData.CitizenData.EnterLocation;
	}

	citizen->MovementComponent->SetMaxSpeed(citizen->Energy);
}

void UDiplosimSaveGame::InitialiseConstructionManager(ACamera* Camera, FActorSaveData& ActorData, FActorSaveData SavedData, int32 Index)
{
	for (int32 i = 0; i < Camera->ConstructionManager->Construction.Num(); i++)
		if (Saves[Index].CameraData.ConstructionData[i].BuilderName == SavedData.Name)
			Camera->ConstructionManager->Construction[i].Builder = Cast<ABuilder>(SavedData.Actor);
}

void UDiplosimSaveGame::InitialiseCitizenManager(ACamera* Camera, FActorSaveData& ActorData, FActorSaveData SavedData, int32 Index)
{
	if (!SavedData.Actor->IsA<ACitizen>())
		return;

	FCitizenManagerData cmData = Saves[Index].CameraData.CitizenManagerData;

	ACitizen* citizen = Cast<ACitizen>(SavedData.Actor);

	int32 count = 0;
	for (FPersonalityData personalityData : cmData.PersonalitiesData) {
		if (!personalityData.CitizenNames.Contains(SavedData.Name))
			continue;

		FPersonality personality;
		personality.Trait = personalityData.Trait;

		int32 index = Camera->CitizenManager->Personalities.Find(personality);

		Camera->CitizenManager->Personalities[index].Citizens.Add(citizen);
		count++;

		citizen->ApplyTraitAffect(Camera->CitizenManager->Personalities[index].Affects);

		if (count == 2)
			break;
	}
}

void UDiplosimSaveGame::InitialiseFactions(ACamera* Camera, FActorSaveData& ActorData, FActorSaveData SavedData, int32 Index)
{
	for (FFactionData data : Saves[Index].CameraData.FactionData) {
		FFactionStruct* faction = Camera->ConquestManager->GetFaction(data.Name);

		// Politics
		for (int32 i = 0; i < faction->Politics.Parties.Num(); i++) {
			if (!SavedData.Actor->IsA<ACitizen>())
				continue;

			ACitizen* citizen = Cast<ACitizen>(SavedData.Actor);

			FPartyStruct& party = faction->Politics.Parties[i];
			FPartyData partyData = data.PoliticsData.PartiesData[i];

			if (partyData.MembersName.Contains(SavedData.Name))
				party.Members.Add(citizen, *partyData.MembersName.Find(SavedData.Name));

			if (SavedData.Name == partyData.LeaderName)
				party.Leader = citizen;
		}

		// Police
		if (data.PoliceData.ArrestedNames.Contains(SavedData.Name))
			faction->Police.Arrested.Add(Cast<ACitizen>(SavedData.Actor), *data.PoliceData.ArrestedNames.Find(SavedData.Name));

		for (int32 i = 0; i < faction->Police.PoliceReports.Num(); i++) {
			if (!SavedData.Actor->IsA<ACitizen>())
				continue;

			ACitizen* citizen = Cast<ACitizen>(SavedData.Actor);

			FPoliceReport& report = faction->Police.PoliceReports[i];
			FPoliceReportData reportData = data.PoliceData.PoliceReportsData[i];

			if (reportData.WantedNames.Contains(SavedData.Name))
				report.Wanted.Add(citizen);
		}

		// Events
		for (int32 i = 0; i < faction->Events.Num(); i++) {
			FEventStruct& event = faction->Events[i];
			FEventData eventData = data.EventsData[i];

			if (SavedData.Name == eventData.VenueName) {
				event.Venue = Cast<ABuilding>(SavedData.Actor);

				if (eventData.Type == EEventType::Marriage && eventData.bStarted)
					Camera->EventsManager->ActivateWeddingSystem(event.Venue);
			}

			if (eventData.WhitelistNames.Contains(SavedData.Name))
				event.Whitelist.Add(Cast<ACitizen>(SavedData.Actor));

			if (eventData.AttendeesNames.Contains(SavedData.Name))
				event.Attendees.Add(Cast<ACitizen>(SavedData.Actor));
		}

		// Army
		for (int32 i = 0; i < data.ArmiesData.Num(); i++) {
			if (data.ArmiesData[i].Target == SavedData.Name) {
				faction->Armies[i].Target = SavedData.Actor;

				break;
			}
			else if(data.ArmiesData[i].CitizensNames.Contains(SavedData.Name)) {
				Camera->ArmyManager->AddToArmy(i, { Cast<ACitizen>(SavedData.Actor) }, true);

				break;
			}
		}

		Camera->ConquestManager->DiplomacyComponent->SetFactionCulture(faction);
	}
}

void UDiplosimSaveGame::InitialiseGamemode(ACamera* Camera, ADiplosimGameModeBase* Gamemode, FActorSaveData& ActorData, FActorSaveData SavedData, int32 Index)
{
	FGamemodeData* gamemodeData = &Saves[Index].CameraData.GamemodeData;

	for (int32 i = 0; i < Gamemode->WavesData.Num(); i++) {
		FWaveStruct& wave = Gamemode->WavesData[i];
		FWaveData waveData = gamemodeData->WaveData[i];

		TArray<FString> keys;
		waveData.DiedTo.GenerateKeyArray(keys);
		for (int32 j = 0; j < wave.DiedTo.Num(); j++) {
			if (keys[j] != SavedData.Name)
				continue;

			wave.DiedTo[j].Actor = SavedData.Actor;

			break;
		}

		if (waveData.Threats.Contains(SavedData.Name))
			wave.Threats.Add(SavedData.Actor);
	}
}

void UDiplosimSaveGame::InitialiseResources(ACamera* Camera, FActorSaveData& ActorData, FResourceData& ResourceData, FActorSaveData SavedData)
{
	AResource* resource = Cast<AResource>(ActorData.Actor);

	for (int32 i = 0; i < resource->WorkerStruct.Num(); i++) {
		FWorkerStruct& workerStruct = resource->WorkerStruct[i];
		FWorkerData workerData = ResourceData.WorkersData[i];

		if (!workerData.CitizenNames.Contains(SavedData.Name))
			continue;

		workerStruct.Citizens.Add(Cast<ACitizen>(SavedData.Actor));

		break;
	}
}