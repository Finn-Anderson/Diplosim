#include "Buildings/Building.h"

#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NavigationSystem.h"
#include "Components/Widget.h"
#include "GameFramework/SpringArmComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/AudioComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMeshSocket.h"

#include "AI/DiplosimAIController.h"
#include "AI/AIMovementComponent.h"
#include "AI/Citizen/Citizen.h"
#include "AI/Citizen/Components/BuildingComponent.h"
#include "Buildings/House.h"
#include "Buildings/Misc/Road.h"
#include "Buildings/Misc/Festival.h"
#include "Buildings/Misc/Special/Special.h"
#include "Buildings/Work/Booster.h"
#include "Buildings/Work/Defence/Wall.h"
#include "Buildings/Work/Defence/Trap.h"
#include "Buildings/Work/Defence/Fort.h"
#include "Buildings/Work/Production/Farm.h"
#include "Buildings/Work/Production/InternalProduction.h"
#include "Buildings/Work/Service/Builder.h"
#include "Buildings/Work/Service/FireStation.h"
#include "Buildings/Work/Service/Trader.h"
#include "Buildings/Work/Service/Stockpile.h"
#include "Map/Grid.h"
#include "Map/AIVisualiser.h"
#include "Map/AIInstancedStaticMeshComponent.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Map/Resources/Vegetation.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/CameraShakeManager.h"
#include "Player/Managers/ResourceManager.h"
#include "Player/Managers/ConstructionManager.h"
#include "Player/Managers/DiplosimTimerManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Player/Managers/PoliceManager.h"
#include "Player/Components/BuildComponent.h"
#include "Player/Components/SaveGameComponent.h"
#include "Universal/EggBasket.h"
#include "Universal/HealthComponent.h"
#include "Universal/DiplosimUserSettings.h"
#include "DebugManager.h"

ABuilding::ABuilding()
{
	PrimaryActorTick.bCanEverTick = false;

	BuildingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BuildingMesh"));
	BuildingMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BuildingMesh->SetCollisionObjectType(ECollisionChannel::ECC_WorldDynamic);
	BuildingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Overlap);
	BuildingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldDynamic, ECollisionResponse::ECR_Overlap);
	BuildingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldStatic, ECollisionResponse::ECR_Overlap);
	BuildingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Destructible, ECollisionResponse::ECR_Overlap);
	BuildingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Block);
	BuildingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_GameTraceChannel1, ECollisionResponse::ECR_Overlap);
	BuildingMesh->SetCanEverAffectNavigation(false);
	BuildingMesh->SetGenerateOverlapEvents(false);
	BuildingMesh->bFillCollisionUnderneathForNavmesh = true;
	BuildingMesh->PrimaryComponentTick.bCanEverTick = false;

	RootComponent = BuildingMesh;

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	HealthComponent->MaxHealth = 100;
	HealthComponent->Health = HealthComponent->MaxHealth;

	ParticleComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("ParticleComponent"));
	ParticleComponent->SetupAttachment(RootComponent, "ParticleSocket");
	ParticleComponent->SetUseAutoManageAttachment(true);
	ParticleComponent->SetCastShadow(true);
	ParticleComponent->AutoAttachSocketName = "ParticleSocket";
	ParticleComponent->bAutoActivate = false;

	DecalComponent = CreateDefaultSubobject<UDecalComponent>("DecalComponent");
	DecalComponent->SetupAttachment(RootComponent);
	DecalComponent->DecalSize = FVector(1500.0f, 1500.0f, 1500.0f);
	DecalComponent->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	DecalComponent->SetVisibility(false);

	GroundDecalComponent = CreateDefaultSubobject<UDecalComponent>("GroundDecalComponent");
	GroundDecalComponent->SetupAttachment(RootComponent);
	GroundDecalComponent->FadeScreenSize = 0.0f;
	GroundDecalComponent->DecalSize = FVector(1.0f, 100.0f, 100.0f);
	GroundDecalComponent->SetRelativeLocation(FVector(0.0f, 0.0f, -0.75f));
	GroundDecalComponent->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	GroundDecalComponent->SetVisibility(false);

	Emissiveness = 0.0f;
	bBlink = false;

	Capacity = 2;
	Space = 0;
	DefaultAmount = 0.0f;

	bHideCitizen = true;
	bLight = false;

	bInstantConstruction = bUnique = bCoastal = bCanMove = bCanDestroy = bCanBuildOnBridge = false;
	CanBuildOnTop = EBuildOnTop::None;

	ActualMesh = nullptr;

	bConstant = false;

	bAffectBuildingMesh = false;

	BuildingName = "";

	SeedNum = 0;

	Tier = 1;

	bOperate = true;

	FactionName = "";
}

void ABuilding::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	Camera = PController->GetPawn<ACamera>();

	if (!Colours.IsEmpty()) {
		int32 index = Camera->Stream.RandRange(0, Colours.Num() - 1);

		SetBuildingColour(Colours[index].R, Colours[index].G, Colours[index].B);
	}
	else {
		float r = Camera->Stream.FRandRange(0.0f, 1.0f);
		float g = Camera->Stream.FRandRange(0.0f, 1.0f);
		float b = Camera->Stream.FRandRange(0.0f, 1.0f);

		SetBuildingColour(r, g, b);
	}

	BuildingMesh->SetCustomPrimitiveDataFloat(5, Emissiveness);

	float blink = 0.0f;
	if (bBlink)
		blink = 1.0f;

	BuildingMesh->SetCustomPrimitiveDataFloat(6, blink);

	InitialiseCapacityStruct();

	if (Camera->SaveGameComponent->Checklist.bLoad)
		return;

	SetTier(Tier);

	if (ParticleComponent->GetAsset() != nullptr && HealthComponent->GetHealth() > 0 && !IsA<ATrap>() && !IsA<ATrader>())
		ParticleComponent->Activate();
}

void ABuilding::SetLights(int32 Hour)
{
	float oldLights = 0.0f;
	if (BuildingMesh->GetCustomPrimitiveData().Data.Num() > 7)
		oldLights = BuildingMesh->GetCustomPrimitiveData().Data[7];

	float newLights = 0.0f;
	if ((Capacity == 0 || !Inside.IsEmpty()) && (Hour >= 18 || Hour < 6))
		newLights = 1.0f;

	if (oldLights != newLights) {
		BuildingMesh->SetCustomPrimitiveDataFloat(7, newLights);

		if (bLight)
			ParticleComponent->SetActive(newLights == 1.0f);
	}
}

void ABuilding::ToggleDecalComponentVisibility(bool bVisible)
{
	if (!DecalComponent)
		return;

	if (!IsValid(DecalComponent->GetDecalMaterial()) || Camera->ConstructionManager->IsBeingConstructed(this, nullptr) || BuildingMesh->GetOverlayMaterial() == Camera->BuildComponent->BlockedMaterial)
		bVisible = false;

	if (DecalComponent->GetVisibleFlag() == bVisible)
		return;

	DecalComponent->SetVisibility(bVisible);

	if (!Camera->SaveGameComponent->Checklist.bLoad)
		Camera->BuildComponent->DisplayInfluencedBuildings(this, bVisible);
}

bool ABuilding::GetDecalComponentVisibility()
{
	if (!DecalComponent)
		return false;

	return DecalComponent->GetVisibleFlag();
}

void ABuilding::InitialiseSeeds()
{
	for (int32 i = Seeds.Num() - 1; i > -1; i--) {
		for (UStaticMesh* mesh : Seeds[i].Meshes) {
			if (mesh != nullptr)
				continue;

			Seeds.RemoveAt(i);
			break;
		}
	}
}

void ABuilding::SetSeed(int32 Seed)
{
	if (Seeds.IsEmpty()) {
		SetStorage();

		return;
	}

	if (bAffectBuildingMesh) {
		BuildingMesh->SetStaticMesh(Seeds[Seed].Meshes[0]);

		FVector size = BuildingMesh->GetStaticMesh()->GetBounds().GetBox().GetSize();

		if (IsA<AFestival>())
			Cast<AFestival>(this)->BoxAreaAffect->SetBoxExtent(FVector(size.X / 2.0f, size.Y / 2.0f, 20.0f));
		else if (IsA<AFort>()) {
			AFort* fort = Cast<AFort>(this);
			int32 range = fort->GetZ() * 400.0f;

			fort->DecalComponent->DecalSize = FVector(range);
			fort->RangeComponent->SetSphereRadius(range);
		}

		if (Seeds[Seed].Health != -1) {
			HealthComponent->MaxHealth = Seeds[Seed].Health;
			HealthComponent->Health = HealthComponent->MaxHealth;
		}

		if (Seeds[Seed].Capacity != -1) {
			if (IsA<AFestival>())
				Space = Seeds[Seed].Capacity;
			else {
				Capacity = Seeds[Seed].Capacity;

				InitialiseCapacityStruct();
			}
		}

		if (!Seeds[Seed].Cost.IsEmpty()) {
			CostList = Seeds[Seed].Cost;

			if (IsA<ARoad>() || IsA<AFestival>()) {
				if (Tier == 1)
					CostList.RemoveAt(CostList.Num() - 1);
				else if (Tier == 2 && CostList.Num() == 3)
					CostList.RemoveAt(CostList.Num() - 2);
			}
		}

		if (IsA<ATrap>()) {
			ATrap* trap = Cast<ATrap>(this);
			trap->bExplode = Seeds[Seed].bExplosive;

			if (Seeds[Seed].bExplosive)
				DecalComponent->DecalSize = FVector(trap->Range);
			else
				DecalComponent->DecalSize = FVector(0.0f);
		}
	}
	else {
		TArray<UStaticMeshComponent*> components;
		GetComponents<UStaticMeshComponent>(components);

		for (UStaticMeshComponent* component : components)
			if (component != BuildingMesh)
				component->DestroyComponent();

		TArray<FName> sockets = BuildingMesh->GetAllSocketNames();

		for (FName socket : sockets) {
			if (!socket.ToString().Contains("Random"))
				continue;

			int32 num = 0;
			int32 angle = Camera->Stream.RandRange(0, 3);

			if (IsA<AInternalProduction>())
				angle = 0;

			if (Seeds[Seed].Meshes.Num() > 1) {
				FString result = socket.ToString().Replace(TEXT("Random"), TEXT(""), ESearchCase::IgnoreCase);
				num = FCString::Atoi(*result) - 1;
			}

			UStaticMeshComponent* meshComp = NewObject<UStaticMeshComponent>(this, UStaticMeshComponent::StaticClass());
			meshComp->SetCollisionObjectType(ECollisionChannel::ECC_WorldDynamic);
			meshComp->SetCollisionResponseToAllChannels(ECR_Ignore);
			meshComp->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Overlap);
			meshComp->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Overlap);
			meshComp->SetStaticMesh(Seeds[Seed].Meshes[num]);
			meshComp->SetupAttachment(BuildingMesh, socket);
			meshComp->SetRelativeRotation(FRotator(0.0f, 90.0f * angle, 0.0f));
			meshComp->RegisterComponent();

			meshComp->SetCustomPrimitiveDataFloat(1, ChosenColour.R);
			meshComp->SetCustomPrimitiveDataFloat(2, ChosenColour.G);
			meshComp->SetCustomPrimitiveDataFloat(3, ChosenColour.B);

			if (IsA<AFarm>())
				meshComp->SetRelativeScale3D(FVector(1.0f, 1.0f, Cast<AFarm>(this)->CropHeight));

			const UStaticMeshSocket* pSocket = meshComp->GetSocketByName("ParticleSocket");

			if (pSocket != nullptr) {
				UStaticMeshSocket* p = const_cast<UStaticMeshSocket*>(meshComp->GetSocketByName("ParticleSocket"));

				UStaticMeshSocket* s = const_cast<UStaticMeshSocket*>(BuildingMesh->GetSocketByName("ParticleSocket"));
				s->RelativeLocation = p->RelativeLocation;
			}
		}

		if (IsA<AFarm>()) {
			AFarm* farm = Cast<AFarm>(this);

			farm->Crop = Seeds[Seed].Resource;
			farm->Yield = Seeds[Seed].Yield;
			farm->TimeLengthHours = Seeds[Seed].TimeLength;

			BuildingName = Seeds[Seed].Name;
		}
		else if (Seeds[Seed].Resource != nullptr) {
			AInternalProduction* prod = Cast<AInternalProduction>(this);

			prod->ResourceToOverlap = Seeds[Seed].Resource;
			prod->MaxYield = Seeds[Seed].Yield;
			prod->TimeLength = Seeds[Seed].TimeLength;

			prod->WorkHat = Seeds[Seed].WorkHat;
		}
	}

	CanBuildOnTop = Seeds[Seed].CanBuildOnTop;
	bCanBuildOnBridge = Seeds[Seed].bCanBuildOnBridge;

	ParticleComponent->SetAsset(Seeds[Seed].NiagaraSystem);
	Sound = Seeds[Seed].Sound;

	if (Seeds[Seed].Name != "") {
		FString name = "";
		if (IsA<ARoad>() || IsA<AFestival>()) {
			if (Tier == 1)
				name = "Dirt ";
			else
				name = "Stone ";
		}

		BuildingName = name + Seeds[Seed].Name;

		Camera->UpdateDisplayName();
	}

	SeedNum = Seed;

	SetStorage();

	if (IsA<ARoad>())
		Cast<ARoad>(this)->RefreshRoads();

	if (FactionName == Camera->ColonyName && !Camera->SaveGameComponent->IsLoading())
		Camera->DisplayInteract(this);

	if (Camera->BuildComponent->Buildings.Contains(this))
		Camera->BuildComponent->DisplayValidLocation();
}

void ABuilding::SetStorage()
{
	for (int32 i = Storage.Num() - 1; i > -1; i--) {
		if (Storage[i].Amount > 0)
			continue;

		Storage.RemoveAt(i);
	}

	TArray<TSubclassOf<AResource>> resources = Camera->ResourceManager->GetResources(this);

	for (TSubclassOf<AResource> resource : resources) {
		FItemStruct itemStruct;
		itemStruct.Resource = resource;

		if (Storage.Contains(itemStruct))
			continue;

		Storage.Add(itemStruct);
	}
}

int32 ABuilding::GetTier()
{
	return Tier;
}

void ABuilding::SetTier(int32 Value)
{
	Tier = Value;

	SetSeed(SeedNum);

	if (IsA<ARoad>() || IsA<AFestival>()) {
		float r = 0;
		float g = 0;
		float b = 0;

		if (Value == 1) {
			r = 0.473531f;
			g = 0.361307f;
			b = 0.187821f;
		}
		else if (Value == 2) {
			r = 0.571125f;
			g = 0.590619f;
			b = 0.64448f;
		}

		SetBuildingColour(r, g, b);
	}
}

void ABuilding::SetBuildingColour(float R, float G, float B)
{
	BuildingMesh->SetCustomPrimitiveDataFloat(1, R);
	BuildingMesh->SetCustomPrimitiveDataFloat(2, G);
	BuildingMesh->SetCustomPrimitiveDataFloat(3, B);

	ChosenColour = FLinearColor(R, G, B);
}

TArray<FItemStruct> ABuilding::GetRebuildCost()
{
	TArray<FItemStruct> items = CostList;
	
	if (!IsA<ASpecial>())
		for (FItemStruct& item : items)
			item.Amount = FMath::CeilToInt(item.Amount / 3.0f);

	return items;
}

void ABuilding::Rebuild(FString NewFactionName)
{
	if (!Cast<UDebugManager>(Camera->PController->CheatManager)->bInstantBuildCheat) {
		for (const FItemStruct& item : GetRebuildCost()) {
			int32 amount = Camera->ResourceManager->GetResourceAmount(NewFactionName, item.Resource);

			if (amount < item.Amount) {
				if (NewFactionName == Camera->ColonyName)
					Camera->ShowWarning("Cannot afford building");

				return;
			}
		}
	}

	FactionName = NewFactionName;

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	if (faction->RuinedBuildings.Contains(this))
		faction->RuinedBuildings.Remove(this);

	HealthComponent->Health = HealthComponent->MaxHealth;

	Build(true);

	BuildingMesh->SetCustomPrimitiveDataFloat(8, 0.0f);

	GroundDecalComponent->SetVisibility(false);
}

void ABuilding::Build(bool bRebuild, bool bUpgrade, int32 Grade)
{
	TArray<UStaticMeshComponent*> components;
	GetComponents<UStaticMeshComponent>(components);

	for (UStaticMeshComponent* component : components)
		component->SetOverlayMaterial(nullptr);

	BuildingMesh->SetCanEverAffectNavigation(true);

	BuildingMesh->bReceivesDecals = true;

	if (ParticleComponent->GetAsset() != nullptr)
		ParticleComponent->Deactivate();

	UResourceManager* rm = Camera->ResourceManager;
	UConstructionManager* cm = Camera->ConstructionManager;

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	TargetList = CostList;

	if (bRebuild)
		TargetList = GetRebuildCost();
	else if (bUpgrade) {
		SetTier(Grade);

		TargetList = GetGradeCost();

		for (int32 i = TargetList.Num() - 1; i > -1; i--) {
			if (TargetList[i].Amount >= 0)
				continue;

			rm->AddUniversalResource(faction, TargetList[i].Resource, FMath::Abs(TargetList[i].Amount) / 2.0f);

			TargetList.RemoveAt(i);
		}
	}

	if (CheckInstant()) {
		OnBuilt();

		if (!Cast<UDebugManager>(Camera->PController->CheatManager)->bInstantBuildCheat)
			for (const FItemStruct& item : TargetList)
				rm->TakeUniversalResource(faction, item.Resource, item.Amount, 0);
	} else {
		for (const FItemStruct& item : TargetList)
			rm->AddCommittedResource(faction, item.Resource, item.Amount);

		cm->AddBuilding(this, EBuildStatus::Construction);

		SetConstructionMesh();
	}

	if (FactionName == Camera->ColonyName)
		Camera->UpdateBuildingInfoDisplay(this, true);
}

void ABuilding::SetConstructionMesh()
{
	ActualMesh = BuildingMesh->GetStaticMesh();
	FVector bSize = ActualMesh->GetBounds().GetBox().GetSize();
	FVector cSize = ConstructionMesh->GetBounds().GetBox().GetSize();

	FVector size = bSize / cSize;

	if (size.Z < 0.75f)
		size.Z = 0.75f;

	BuildingMesh->SetRelativeScale3D(size);
	BuildingMesh->SetStaticMesh(ConstructionMesh);

	TArray<USceneComponent*> components;
	BuildingMesh->GetChildrenComponents(false , components);

	for (USceneComponent* component : components) {
		if (!component->IsA<UStaticMeshComponent>())
			continue;

		component->SetHiddenInGame(true);
	}
}

void ABuilding::DestroyBuilding(bool bCheckAbove, bool bMove)
{
	Camera->BuildComponent->DisplayInfluencedBuildings(this, false);

	if (bMove || IsHidden()) {
		Destroy();

		return;
	}

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	if (faction->Buildings.Contains(this))
		faction->Buildings.Remove(this);

	UResourceManager* rm = Camera->ResourceManager;
	UConstructionManager* cm = Camera->ConstructionManager;

	if (cm->IsBeingConstructed(this, nullptr)) {
		for (const FItemStruct& items : CostList) {
			rm->AddUniversalResource(faction, items.Resource, items.Stored);

			rm->TakeCommittedResource(faction, items.Resource, items.Amount - items.Stored);
		}

		cm->RemoveBuilding(this);
	}
	else if (HealthComponent->GetHealth() > 0)
		for (const FItemStruct& items : CostList)
			rm->AddUniversalResource(faction, items.Resource, items.Stored / 2.0f);

	if (IsA(Camera->BuildComponent->FoundationClass)) {
		FTileStruct* tile = Camera->Grid->GetTileFromLocation(GetActorLocation());

		if (tile->bRiver)
			Camera->Grid->HISMRiver->PerInstanceSMCustomData[tile->Instance * 4] = 1.0f;
	}

	for (const FItemStruct& item : Storage)
		rm->TakeLocalResource(item.Resource, this, item.Amount);

	for (ACitizen* citizen : Inside) {
		if (!IsValid(citizen) || GetOccupied().Contains(citizen))
			continue;

		citizen->AIController->DefaultAction();
	}

	for (ACitizen* citizen : GetOccupied()) {
		if (!IsValid(citizen))
			continue;

		RemoveCitizen(citizen);

		citizen->AIController->DefaultAction();
	}

	if (!Camera->BuildComponent->Buildings.Contains(this) && (IsA(Camera->BuildComponent->FoundationClass) || IsA(Camera->BuildComponent->RampClass) || IsA<ARoad>())) {
		if (IsA(Camera->BuildComponent->FoundationClass)) {
			FCollisionQueryParams params;
			params.AddIgnoredActor(this);
			params.AddIgnoredActor(Camera->Grid);

			FHitResult hit;

			while (bCheckAbove) {
				if (GetWorld()->LineTraceSingleByChannel(hit, GetActorLocation() + FVector(0.0f, 0.0f, 20000.0f), GetActorLocation(), ECollisionChannel::ECC_Visibility, params) && hit.GetActor()->GetActorLocation().Z > GetActorLocation().Z)
					Cast<ABuilding>(hit.GetActor())->DestroyBuilding(false);
				else
					bCheckAbove = false;
			}
		}

		FTileStruct* tile = Camera->Grid->GetTileFromLocation(GetActorLocation());

		if (IsA(Camera->BuildComponent->FoundationClass))
			tile->Level--;
		else if (IsA(Camera->BuildComponent->RampClass))
			tile->bRamp = false;
	}

	Camera->PoliceManager->RepositionCriminals(this);

	rm->UpdateResourceCapacityUI(this);

	if (FactionName == Camera->ColonyName)
		Camera->UpdateBuildingInfoDisplay(this, false);

	Destroy();
}

TArray<FItemStruct> ABuilding::GetGradeCost()
{
	if (Seeds.IsEmpty())
		return CostList;

	TArray<FItemStruct> items;

	items = Seeds[SeedNum].Cost;

	for (FItemStruct item : Seeds[SeedNum].Cost) {
		item.Amount = -item.Amount;

		int32 index = items.Find(item);

		if (index != INDEX_NONE)
			items[index].Amount += item.Amount;
		else
			items.Add(item);
	}

	return items;
}

void ABuilding::OnBuilt()
{
	if (ActualMesh != nullptr) {
		BuildingMesh->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
		BuildingMesh->SetStaticMesh(ActualMesh);

		TArray<USceneComponent*> components;
		BuildingMesh->GetChildrenComponents(false, components);

		for (USceneComponent* component : components) {
			if (!component->IsA<UStaticMeshComponent>())
				continue;

			component->SetHiddenInGame(false);
		}
	}

	if (IsA(Camera->BuildComponent->FoundationClass))
		BuildingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_GameTraceChannel1, ECollisionResponse::ECR_Block);

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);
	faction->Buildings.Add(this);

	if (ParticleComponent->GetAsset() != nullptr) {
		ParticleComponent->SetVariableFloat("Volume", Camera->Settings->GetAmbientVolume() * Camera->Settings->GetMasterVolume());

		if (bConstant)
			ParticleComponent->Activate();
	}

	SetLights(Camera->Grid->AtmosphereComponent->Calendar.Hour);

	if (Sound && GetCapacity() == 0)
		Camera->AudioManager->PlayAmbientSound(GetName(), this, Sound, BuildingMesh->DoesSocketExist("ParticleSocket") ? BuildingMesh->GetSocketLocation("ParticleSocket") : GetActorLocation(), true, true);

	Camera->ResourceManager->UpdateResourceCapacityUI(this);
}

void ABuilding::AlterOperate()
{
	bOperate = !bOperate;

	if (bOperate)
		return;

	for (ACitizen* citizen : GetOccupied())
		RemoveCitizen(citizen);
}

//
// Capacity
//
void ABuilding::UpdateOccupantsUI()
{
	if (FactionName != Camera->ColonyName)
		return;

	if (IsInGameThread())
		Camera->UpdateBuildingOccupantsDisplay(this);
	else
		Async(EAsyncExecution::TaskGraphMainTick, [this]() { Camera->UpdateBuildingOccupantsDisplay(this); });
}

void ABuilding::InitialiseCapacityStruct()
{
	if (IsA<AFestival>())
		return;

	Occupied.Empty();

	for (int32 i = 0; i < GetCapacity(); i++)
		Occupied.Add(FCapacityStruct());
}

bool ABuilding::AddCitizen(ACitizen* Citizen)
{
	if (GetCapacity() <= GetOccupied().Num() || !bOperate)
		return false;

	UpdateOccupantsUI();

	return true;
}

bool ABuilding::RemoveCitizen(ACitizen* Citizen)
{
	if (!GetOccupied().Contains(Citizen))
		return false;

	if (Citizen->BuildingComponent->BuildingAt == this ||  Citizen->HealthComponent->GetHealth() != 0)
		Leave(Citizen);

	UpdateOccupantsUI();

	for (ACitizen* citizen : GetVisitors(Citizen))
		RemoveVisitor(Citizen, citizen);

	if (GetOccupied().IsEmpty())
		Camera->PoliceManager->RepositionCriminals(this);

	return true;
}

ACitizen* ABuilding::GetOccupant(class ACitizen* Citizen)
{
	if (GetOccupied().Contains(Citizen))
		return Citizen;

	for (FCapacityStruct capacityStruct : Occupied) {
		if (!capacityStruct.Visitors.Contains(Citizen))
			continue;

		return capacityStruct.Citizen;
	}

	return nullptr;
}

TArray<ACitizen*> ABuilding::GetVisitors(ACitizen* Occupant)
{
	FCapacityStruct capacityStruct;
	capacityStruct.Citizen = Occupant;

	int32 index = Occupied.Find(capacityStruct);

	if (index == INDEX_NONE)
		return {};

	return Occupied[index].Visitors;
}

TArray<class ACitizen*> ABuilding::GetAllCitizens()
{
	TArray<ACitizen*> citizens;

	for (FCapacityStruct capacityStruct : Occupied) {
		if (!IsValid(capacityStruct.Citizen))
			continue;

		citizens.Add(capacityStruct.Citizen);
		citizens.Append(capacityStruct.Visitors);
	}

	return citizens;
}

bool ABuilding::IsAVisitor(ACitizen* Citizen)
{
	if (!GetOccupied().Contains(Citizen))
		return true;

	return false;
}

void ABuilding::AddVisitor(ACitizen* Occupant, ACitizen* Visitor)
{
	FCapacityStruct capacityStruct;
	capacityStruct.Citizen = Occupant;

	int32 index = Occupied.Find(capacityStruct);

	if (index == INDEX_NONE)
		return;

	Occupied[index].Visitors.Add(Visitor);

	if (!IsA<AFestival>())
		Visitor->AIController->DefaultAction();

	UpdateOccupantsUI();
}

void ABuilding::RemoveVisitor(ACitizen* Occupant, ACitizen* Visitor)
{
	FCapacityStruct capacityStruct;
	capacityStruct.Citizen = Occupant;

	int32 index = Occupied.Find(capacityStruct);

	if (index != INDEX_NONE)
		Occupied[index].Visitors.Remove(Visitor);

	if (Visitor->BuildingComponent->BuildingAt == this)
		Leave(Visitor);

	Visitor->AIController->DefaultAction();

	UpdateOccupantsUI();
}

int32 ABuilding::GetNumOfOccupantsAndVisitors()
{
	int32 num = 0;

	for (FCapacityStruct capacityStruct : Occupied) {
		if (!IsValid(capacityStruct.Citizen))
			continue;

		num++;

		num += capacityStruct.Visitors.Num();
	}

	return num;
}

void ABuilding::UpdateAmount(int32 Index, float NewAmount)
{
	if (Index == INDEX_NONE)
		for (FCapacityStruct& capacityStruct : Occupied)
			capacityStruct.Amount = NewAmount;
	else
		Occupied[Index].Amount = NewAmount;

	if (FactionName == Camera->ColonyName)
		Camera->UpdateBuildingMinMaxAmountDisplay(this);
}

float ABuilding::GetAmount(ACitizen* Citizen)
{
	ACitizen* occupant = GetOccupant(Citizen);

	FCapacityStruct capacityStruct;
	capacityStruct.Citizen = occupant;

	int32 index = Occupied.Find(capacityStruct);

	if (index == INDEX_NONE)
		return 0;

	return GetIndexAmount(index);
}

float ABuilding::GetIndexAmount(int32 Index)
{
	return Occupied[Index].Amount;
}

void ABuilding::GetMinMaxAmount(float& Min, float& Max)
{
	Min = 1000000;
	Max = INDEX_NONE;

	for (FCapacityStruct capacityStruct : Occupied) {
		if (capacityStruct.bBlocked)
			continue;

		if (capacityStruct.Amount < Min)
			Min = capacityStruct.Amount;

		if (capacityStruct.Amount > Max)
			Max = capacityStruct.Amount;
	}
}

void ABuilding::UpdateBlocked(int32 Index, bool bNewBlocked)
{
	Occupied[Index].bBlocked = bNewBlocked;

	if (Occupied[Index].bBlocked && IsValid(Occupied[Index].Citizen))
		RemoveCitizen(Occupied[Index].Citizen);
}

bool ABuilding::GetBlocked(int32 Index)
{
	return Occupied[Index].bBlocked;
}

bool ABuilding::IsOccupied(int32 Index)
{
	return IsValid(Occupied[Index].Citizen);
}

int32 ABuilding::GetCapacity()
{
	return Capacity;
}

int32 ABuilding::GetSpace()
{
	return Space;
}

TArray<ACitizen*> ABuilding::GetOccupied()
{
	TArray<ACitizen*> citizens;

	for (FCapacityStruct& capacityStruct : Occupied)
		if (IsValid(capacityStruct.Citizen))
			citizens.Add(capacityStruct.Citizen);

	return citizens;
}

TArray<ACitizen*> ABuilding::GetCitizensAtBuilding()
{
	TArray<ACitizen*> citizens;

	for (ACitizen* citizen : GetAllCitizens()) {
		if (citizen->BuildingComponent->BuildingAt != this)
			continue;

		citizens.Add(citizen);
	}

	return citizens;
}

void ABuilding::StoreSocketLocations()
{
	SocketList.Empty();
	
	TArray<FName> sockets = BuildingMesh->GetAllSocketNames();

	FSocketStruct socketStruct;

	for (FName socket : sockets) {
		if (!socket.ToString().Contains("Position"))
			continue;

		socketStruct.Name = socket;
		socketStruct.SocketLocation = BuildingMesh->GetSocketLocation(socket);
		socketStruct.SocketRotation = BuildingMesh->GetSocketRotation(socket);

		SocketList.Add(socketStruct);
	}
}

void ABuilding::SetSocketLocation(ACitizen* Citizen)
{
	if (!GetOccupied().Contains(Citizen) && !GetVisitors(nullptr).Contains(Citizen))
		return;

	bool bAnim = false;

	FSocketStruct socketStruct;
	socketStruct.Citizen = Citizen;

	int32 index = SocketList.Find(socketStruct);

	if (index == INDEX_NONE && !SocketList.IsEmpty()) {
		for (int32 i = 0; i < SocketList.Num(); i++) {
			if (SocketList[i].Citizen != nullptr)
				continue;

			SocketList[i].Citizen = Citizen;

			index = i;

			break;
		}
	}

	EAnim anim = EAnim::Still;

	if (!AnimSockets.IsEmpty()) {
		TArray<FName> keys;
		AnimSockets.GenerateKeyArray(keys);

		if (keys[0] == FName("All"))
			anim = *AnimSockets.Find(keys[0]);
		else if (index != INDEX_NONE) {
			EAnim* anm = AnimSockets.Find(SocketList[index].Name);

			if (anm != nullptr)
				anim = *anm;
		}
	}

	if (anim == EAnim::Still && index == INDEX_NONE) {
		Citizen->AIController->StartMovement();

		return;
	}

	if (anim != EAnim::Still) {
		if (IsA<AInternalProduction>()) {
			Citizen->AIController->MoveRequest.SetGoalActor(Camera->ResourceManager->GetResources(this)[0]->GetDefaultObject<AResource>());
			Citizen->AIController->MoveRequest.SetGoalInstance(INDEX_NONE);
		}

		float speed = 2.0f;
		if (!IsA<AFestival>())
			speed = Citizen->GetProductivity();

		Citizen->MovementComponent->SetAnimation(anim, true, speed);
	}

	if (index != INDEX_NONE) {
		Citizen->MovementComponent->Transform.SetRotation(SocketList[index].SocketRotation.Quaternion());
		Citizen->MovementComponent->Transform.SetLocation(SocketList[index].SocketLocation);
	}
}

void ABuilding::Enter(ACitizen* Citizen)
{
	if (Citizen->BuildingComponent->BuildingAt == this)
		return;
	
	Citizen->BuildingComponent->BuildingAt = this;
	Citizen->BuildingComponent->EnterLocation = Citizen->MovementComponent->Transform.GetLocation();

	if (!Inside.Contains(Citizen)) {
		Inside.Add(Citizen);
		Camera->UpdateVisitors(this, Citizen, true);

		SetLights(Camera->Grid->AtmosphereComponent->Calendar.Hour);
	}

	if (GetCitizensAtBuilding().Num() == 1 && !bConstant && ParticleComponent->GetAsset() != nullptr && !IsA<ATrader>())
		ParticleComponent->Activate();

	Citizen->AIController->StopMovement();
	
	UConstructionManager* cm = Camera->ConstructionManager;

	if (bHideCitizen || (cm->IsBeingConstructed(this, nullptr) && cm->IsConstructionJob(this, nullptr))) {
		Citizen->MovementComponent->Transform.SetLocation(GetActorLocation());

		if (Camera->FocusedCitizen == Citizen)
			Camera->Attach(this);
	}
	else
		SetSocketLocation(Citizen);

	if (Citizen->Carrying.Amount > 0)
		StoreResource(Citizen);

	if (!IsValid(Citizen->BuildingComponent->Employment))
		return;

	if (Citizen->BuildingComponent->Employment->IsA<AFireStation>()) {
		AFireStation* station = Cast<AFireStation>(Citizen->BuildingComponent->Employment);
		station->PutOutFire(this, Citizen);
	}
	else if (Citizen->BuildingComponent->Employment->IsA<ABuilder>() && cm->IsBeingConstructed(this, nullptr)) {
		ABuilder* builder = Cast<ABuilder>(Citizen->BuildingComponent->Employment);

		if (cm->IsRepairJob(this, builder))
			builder->StartRepairTimer(Citizen, this);
		else
			builder->CheckCosts(Citizen, this);
	}
	else if (!IsA<AHouse>() && !IsA<ABooster>() && !GetOccupied().Contains(Citizen)) {
		TArray<FItemStruct> items;
		ABuilding* deliverTo = nullptr;

		if (Citizen->BuildingComponent->Employment->IsA<ABuilder>()) {
			ABuilder* builder = Cast<ABuilder>(Citizen->BuildingComponent->Employment);

			deliverTo = cm->GetBuilding(builder);
			items = deliverTo->TargetList;
		}
		else if (Citizen->AIController->MoveRequest.GetGoalInstance() != INDEX_NONE && (Citizen->BuildingComponent->Employment->IsA<AStockpile>() || Citizen->BuildingComponent->Employment->IsA<ATrader>() || Citizen->BuildingComponent->Employment->IsA<AInternalProduction>())) {
			deliverTo = Citizen->BuildingComponent->Employment;

			FItemStruct item = Storage[Citizen->AIController->MoveRequest.GetGoalInstance()];
			item.Amount = 10;

			if (Citizen->BuildingComponent->Employment->IsA<ATrader>()) {
				ATrader* trader = Cast<ATrader>(Citizen->BuildingComponent->Employment);
				int32 index = trader->Orders[0].SellingItems.Find(item);
				item.Amount = FMath::Min(trader->Orders[0].SellingItems[index].Amount - trader->Orders[0].SellingItems[index].Stored, 10);

				Camera->ResourceManager->TakeCommittedResource(Camera->ConquestManager->GetFaction(FactionName), item.Resource, item.Amount);
			}
			else if (Citizen->BuildingComponent->Employment->IsA<AStockpile>()) {
				AStockpile* stockpile = Cast<AStockpile>(Citizen->BuildingComponent->Employment);
				item.Amount = FMath::Min(stockpile->GetFreeStorage(), 10);
			}

			items.Add(item);
		}
		
		if (deliverTo == nullptr)
			return;
		else if (items.IsEmpty())
			Citizen->AIController->AIMoveTo(deliverTo);
		else
			CarryResources(Citizen, deliverTo, items);
	}
}

void ABuilding::Leave(ACitizen* Citizen)
{
	Citizen->BuildingComponent->BuildingAt = nullptr;

	FVector location = Citizen->BuildingComponent->EnterLocation;
	Citizen->BuildingComponent->EnterLocation = FVector::Zero();

	Inside.Remove(Citizen);
	Camera->UpdateVisitors(this, Citizen, false);
	SetLights(Camera->Grid->AtmosphereComponent->Calendar.Hour);

	if (GetCitizensAtBuilding().IsEmpty() && !bConstant && ParticleComponent->GetAsset() != nullptr && (!IsA<AWork>() || !Cast<AWork>(this)->bGradualShutdown || !IsA<ATrader>()))
		ParticleComponent->Deactivate();

	FSocketStruct socketStruct;
	socketStruct.Citizen = Citizen;

	int32 index = SocketList.Find(socketStruct);

	if (index != INDEX_NONE)
		SocketList[index].Citizen = nullptr;

	if (!bHideCitizen && index == INDEX_NONE)
		return;

	if (Camera->FocusedCitizen == Citizen) {
		auto info = Camera->Grid->AIVisualiser->GetAIHISM(Citizen);

		Camera->Attach(Citizen, info.Key, info.Value);
	}

	FHitResult hit;

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);

	if (BuildingMesh->DoesSocketExist("Entrance")) {
		FVector pos = BuildingMesh->GetSocketLocation("Entrance");

		if (GetWorld()->LineTraceSingleByChannel(hit, pos, pos - FVector(0.0f, 0.0f, 200.0f), ECollisionChannel::ECC_WorldStatic, QueryParams))
			if (hit.GetActor()->IsA<AGrid>() && hit.GetComponent() == Cast<AGrid>(hit.GetActor())->HISMGround)
				location = pos;
	}

	if (location == FVector::Zero())
		return;

	Citizen->MovementComponent->Transform.SetLocation(location);
}

bool ABuilding::CheckInstant()
{
	if (Cast<UDebugManager>(Camera->PController->CheatManager)->bInstantBuildCheat)
		bInstantConstruction = true;

	return bInstantConstruction;
}

void ABuilding::SetNiagaraAudioCameraShake(USoundBase* NiagaraSound, TSubclassOf<class UCameraShakeBase> NiagaraShake, FVector Location, bool bLocalSpace)
{
	FVector point = bLocalSpace ? GetActorLocation() + Location : Location;

	if (NiagaraSound)
		Camera->AudioManager->PlayAmbientSound("ParticleSound", this, NiagaraSound, point, false);

	if (NiagaraShake)
		Camera->CameraShakeManager->CreateCameraShake("ParticleShake", this, NiagaraShake, point, false, 0.0f, 1000.0f);
}

bool ABuilding::CheckStored(ACitizen* Citizen, TArray<FItemStruct> Items)
{
	for (const FItemStruct& item : Items) {
		if (item.Stored == item.Amount + item.Use)
			continue;

		Citizen->AIController->GetGatherSite(item.Resource);

		return false;
	}

	return true;
}

void ABuilding::CarryResources(ACitizen* Citizen, ABuilding* DeliverTo, TArray<FItemStruct> Items)
{
	int32 amount = 0;
	int32 capacity = 10 * Citizen->GetProductivity();

	TSubclassOf<AResource> resource = nullptr;
	int32 stored = 0;

	for (const FItemStruct& item : Storage) {
		if (Items.Contains(item)) {
			resource = item.Resource;

			stored = item.Amount;

			break;
		}
	}

	if (capacity > stored)
		capacity = stored;

	for (const FItemStruct& item : Items) {
		if (resource == item.Resource) {
			amount = FMath::Clamp(item.Amount - item.Stored, 0, capacity);

			break;
		}
	}

	Camera->ResourceManager->TakeLocalResource(resource, this, amount);

	if (Camera->ConstructionManager->IsBeingConstructed(DeliverTo, nullptr)) {
		FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

		Camera->ResourceManager->TakeCommittedResource(faction, resource, amount);
	}

	Citizen->Carry(Cast<AResource>(resource->GetDefaultObject()), amount, DeliverTo);
}

void ABuilding::StoreResource(ACitizen* Citizen)
{
	if (Citizen->Carrying.Type == nullptr)
		return;

	TArray<TSubclassOf<AResource>> resources = Camera->ResourceManager->GetResources(this);
	TSubclassOf<AResource> resource = Citizen->Carrying.Type->GetClass();
	bool bIsBeingConstructed = Camera->ConstructionManager->IsBeingConstructed(this, nullptr);

	if (!bIsBeingConstructed && !resources.IsEmpty() && resources.Contains(resource)) {
		int32 extra = Camera->ResourceManager->AddLocalResource(resource, this, Citizen->Carrying.Amount);

		if (extra > 0)
			AddToBasket(resource, extra);

		Citizen->Carry(nullptr, 0, Citizen->BuildingComponent->Employment);
	}
	else {
		TArray<FItemStruct> items;

		if (bIsBeingConstructed)
			items = TargetList;
		else if (IsA<ATrader>())
			items = Cast<ATrader>(this)->Orders[0].SellingItems;
		else if (IsA<AInternalProduction>())
			items = Cast<AInternalProduction>(this)->Intake;

		if (items.IsEmpty())
			return;

		for (int32 i = 0; i < items.Num(); i++) {
			if (resource != items[i].Resource)
				continue;

			if (bIsBeingConstructed)
				TargetList[i].Stored += Citizen->Carrying.Amount;
			else if (IsA<ATrader>()) 
				Cast<ATrader>(this)->Orders[0].SellingItems[i].Stored += Citizen->Carrying.Amount;
			else
				Cast<AInternalProduction>(this)->Intake[i].Stored += Citizen->Carrying.Amount;

			Citizen->Carry(nullptr, 0, this);

			break;
		}
	}
	
	int32 chance = Camera->Stream.RandRange(1, 100);

	if (chance < 100)
		return;

	Citizen->HealthComponent->TakeHealth(Camera->Stream.RandRange(10, 30), this);
}

void ABuilding::AddToBasket(TSubclassOf<AResource> Resource, int32 Amount)
{
	FGuid id = FGuid().NewGuid();

	TArray<FTimerParameterStruct> params;
	Camera->TimerManager->SetParameter(id, params);
	Camera->TimerManager->CreateTimer("Basket", this, 300.0f, "RemoveFromBasket", params, false);

	FBasketStruct basketStruct;
	basketStruct.ID = id;
	basketStruct.Item.Resource = Resource;
	basketStruct.Item.Amount = Amount;

	Basket.Add(basketStruct);
}

void ABuilding::RemoveFromBasket(FGuid ID)
{
	FBasketStruct basketStruct;
	basketStruct.ID = ID;

	int32 index = Basket.Find(basketStruct);

	if (index == INDEX_NONE)
		return;

	Basket.RemoveAt(index);
}

bool ABuilding::IsCapacityFull()
{
	for (auto& element : Camera->ResourceManager->GetBuildingCapacities(this)) {
		FItemStruct item;
		item.Resource = element.Key;

		int32 index = Storage.Find(item);

		if (index == INDEX_NONE)
			continue;

		if (Storage[index].Amount == element.Value)
			return true;
	}

	return false;
}