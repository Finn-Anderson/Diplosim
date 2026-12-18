#include "Buildings/Misc/Festival.h"

#include "Components/BoxComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"

#include "AI/AIMovementComponent.h"
#include "AI/DiplosimAIController.h"
#include "AI/Citizen/Citizen.h"
#include "Map/Grid.h"
#include "Map/AIVisualiser.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Player/Managers/EventsManager.h"
#include "Universal/HealthComponent.h"

AFestival::AFestival()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	SetActorTickInterval(0.01f);

	FestivalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FestivalMesh"));
	FestivalMesh->SetupAttachment(BuildingMesh);
	FestivalMesh->SetCollisionObjectType(ECollisionChannel::ECC_WorldDynamic);
	FestivalMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECR_Ignore);
	FestivalMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FestivalMesh->SetCanEverAffectNavigation(true);
	FestivalMesh->bFillCollisionUnderneathForNavmesh = true;

	BoxAreaAffect = CreateDefaultSubobject<UBoxComponent>(TEXT("BoxAreaAffect"));
	BoxAreaAffect->SetupAttachment(BuildingMesh);
	BoxAreaAffect->SetRelativeLocation(FVector(0.0f, 0.0f, 20.0f));
	BoxAreaAffect->SetBoxExtent(FVector(150.0f, 150.0f, 20.0f));
	BoxAreaAffect->SetCollisionResponseToAllChannels(ECR_Ignore);
	BoxAreaAffect->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	BoxAreaAffect->SetCanEverAffectNavigation(true);
	BoxAreaAffect->bDynamicObstacle = true;

	ParticleComponent->SetupAttachment(FestivalMesh);
	ParticleComponent->SetUseAutoManageAttachment(false);

	HealthComponent->MaxHealth = 50;
	HealthComponent->Health = HealthComponent->MaxHealth;

	Capacity = 0;

	bHideCitizen = false;
}

void AFestival::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (DeltaTime < 0.001f || DeltaTime > 1.0f)
		return;

	FVector location = GetActorLocation();

	for (FSocketStruct& socket : SocketList) {
		float distance = FVector::Dist(location, socket.SocketLocation);
		
		socket.SocketRotation += FRotator(0.0f, 0.5f / (1.0f + ((distance - 60.0f) / 40.0f) * 0.25f), 0.0f);

		FVector socketLocation = location;
		socketLocation.X += distance * FMath::Cos(socket.SocketRotation.Yaw * (PI / 180));
		socketLocation.Y += distance * FMath::Sin(socket.SocketRotation.Yaw * (PI / 180));
		socket.SocketLocation = socketLocation;

		if (!IsValid(socket.Citizen))
			continue;

		socket.Citizen->MovementComponent->Transform.SetLocation(socket.SocketLocation);
		socket.Citizen->MovementComponent->Transform.SetRotation((socket.SocketRotation + FRotator(0.0f, 90.0f, 0.0f)).Quaternion());
	}
}

void AFestival::Enter(ACitizen* Citizen)
{
	Citizen->MovementComponent->SetPoints({});

	Super::Enter(Citizen);
}

void AFestival::OnBuilt()
{
	Super::OnBuilt();

	CheckForOngoingEvents();
}

bool AFestival::CanHostFestival()
{
	if (FestivalMesh->GetStaticMesh() != nullptr)
		return true;

	FOverlapsStruct overlaps;
	overlaps.bBuildings = true;

	float range = BuildingMesh->GetStaticMesh()->GetBounds().GetBox().GetSize().X / 2.0f - 5.0f;

	TArray<AActor*> actors = Camera->Grid->AIVisualiser->GetOverlaps(Camera, this, range, overlaps, EFactionType::Same);

	return actors.IsEmpty();
}

void AFestival::CheckForOngoingEvents()
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	for (auto& element : Camera->EventsManager->OngoingEvents()) {
		if (element.Key->Name != FactionName)
			continue;

		for (FEventStruct* event : element.Value) {
			if (event->Type != EEventType::Festival)
				continue;

			StartFestival(event->bFireFestival);

			TArray<ACitizen*> citizens = faction->Citizens;
			if (!event->Whitelist.IsEmpty())
				citizens = event->Whitelist;

			for (ACitizen* citizen : citizens)
				Camera->EventsManager->GotoEvent(citizen, event, faction);

			return;
		}
	}
}

void AFestival::StoreSocketLocations()
{
	float count = 1;
	int32 tier = 0;
	int32 amount = 8;

	for (int32 i = 0; i < Space; i++) {
		if (count > amount) {
			amount *= 2;
			count = 1;
			tier++;
		}

		float distance = 60.0f + (40.0f * tier);

		FRotator rotation = GetActorRotation();
		rotation.Yaw += (360.0f * count / amount);
		rotation.Normalize();

		FVector location = GetActorLocation();
		location.X += distance * FMath::Cos(rotation.Yaw * (PI / 180));
		location.Y += distance * FMath::Sin(rotation.Yaw * (PI / 180));

		FSocketStruct socketStruct;
		socketStruct.SocketLocation = location;
		socketStruct.SocketRotation = rotation;

		SocketList.Add(socketStruct);

		count++;
	}
}

void AFestival::StartFestival(bool bFireFestival)
{
	if (!CanHostFestival())
		return;

	Async(EAsyncExecution::TaskGraphMainThread, [this, bFireFestival]() {
		int32 index = 0;

		if (!bFireFestival)
			index = 1;

		FestivalMesh->SetStaticMesh(FestivalStruct[index].Mesh);

		ParticleComponent->SetAsset(FestivalStruct[index].ParticleSystem);

		float z = 2.0f;

		if (!bFireFestival) {
			TArray<FVector> locations;

			TArray<FName> socketNames = FestivalMesh->GetAllSocketNames();

			for (FName socket : socketNames) {
				FTransform transform = FestivalMesh->GetSocketTransform(socket, ERelativeTransformSpace::RTS_Actor);

				locations.Add(transform.GetLocation());
			}

			UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayVector(ParticleComponent, TEXT("SpawnLocations"), locations);

			z = 1.0f;
		}
		else
			ParticleComponent->SetVariableStaticMesh("Fire Mesh", FestivalMesh->GetStaticMesh());

		if (bFireFestival)
			Camera->AudioManager->PlayAmbientSound("Festival", this, Camera->Grid->AtmosphereComponent->FireSound, GetActorLocation(), true, true);
		else
			ParticleComponent->SetVariableObject(TEXT("Callback"), this);

		FestivalMesh->SetRelativeScale3D(FVector(z));
		ParticleComponent->Activate();

		SetActorTickEnabled(true);
	});
}

void AFestival::StopFestival()
{
	for (ACitizen* visitor : GetVisitors(Occupied[0].Citizen)) {
		visitor->AIController->StopMovement();

		RemoveVisitor(Occupied[0].Citizen, visitor);
	}

	Camera->AudioManager->StopAmbientSound("Festival", this);

	Async(EAsyncExecution::TaskGraphMainThread, [this]() {
		FestivalMesh->SetStaticMesh(nullptr);

		ParticleComponent->Deactivate();

		SetActorTickEnabled(false);

		CheckForOngoingEvents();
	});
}