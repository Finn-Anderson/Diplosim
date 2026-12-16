#include "Buildings/Work/Service/Trader.h"

#include "NiagaraComponent.h"
#include "Components/Widget.h"
#include "Components/WidgetComponent.h"

#include "AI/DiplosimAIController.h"
#include "AI/Citizen/Citizen.h"
#include "Map/Grid.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/CameraShakeManager.h"
#include "Player/Managers/ResourceManager.h"
#include "Player/Managers/DiplosimTimerManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Universal/HealthComponent.h"

ATrader::ATrader()
{
	HealthComponent->MaxHealth = 200;
	HealthComponent->Health = HealthComponent->MaxHealth;
}

void ATrader::Enter(ACitizen* Citizen)
{
	Super::Enter(Citizen);

	if (!GetOccupied().Contains(Citizen) || Orders.IsEmpty())
		return;

	Citizen->AIController->MoveRequest.SetGoalInstance(INDEX_NONE);

	if (Orders[0].bCancelled)
		ReturnResource(Citizen);
	else if (CheckStored(Citizen, Orders[0].SellingItems)) {
		if (Orders[0].Wait == 0)
			SubmitOrder();
		else {
			TArray<FTimerParameterStruct> params;
			Camera->TimerManager->SetParameter(Citizen, params);
			Camera->TimerManager->CreateTimer("Order", this, Orders[0].Wait, "SubmitOrder", params, false);
		}
	}
}

void ATrader::Leave(ACitizen* Citizen)
{
	Super::Leave(Citizen);

	if (!GetOccupied().Contains(Citizen) || Orders.IsEmpty() || IsWorking(Citizen, Camera->Grid->AtmosphereComponent->Calendar.Hour))
		return;
}

bool ATrader::CheckStored(ACitizen* Citizen, TArray<FItemStruct> Items)
{
	TMap< TSubclassOf<class AResource>, int32> numFetchingResource;
	for (ACitizen* citizen : GetOccupied()) {
		int32 index = citizen->AIController->MoveRequest.GetGoalInstance();
		if (index == INDEX_NONE)
			continue;

		AActor* goal = citizen->AIController->MoveRequest.GetGoalActor();
		if (!IsValid(goal) || !goal->IsA<ABuilding>())
			continue;

		FItemStruct item = Cast<ABuilding>(goal)->Storage[index];
		int32 value = numFetchingResource.FindOrAdd(item.Resource);
		value += 10;
	}

	for (const FItemStruct& item : Items) {
		int32 fetching = 0;
		if (numFetchingResource.Contains(item.Resource))
			fetching += *numFetchingResource.Find(item.Resource);

		if (item.Amount <= item.Stored + fetching)
			continue;

		Citizen->AIController->GetGatherSite(item.Resource);

		return false;
	}

	return numFetchingResource.IsEmpty();
}

bool ATrader::IsAtWork(ACitizen* Citizen)
{
	bool bWorking = Super::IsAtWork(Citizen);

	if (!bWorking && !Orders.IsEmpty()) {
		AActor* goal = Citizen->AIController->MoveRequest.GetGoalActor();

		if (IsValid(goal) && goal->IsA<ABuilding>() && Citizen->AIController->MoveRequest.GetGoalInstance() != INDEX_NONE)
			bWorking = true;
	}

	return bWorking;
}

void ATrader::SubmitOrder()
{
	if (GetCitizensAtBuilding().IsEmpty())
		return;

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	ParticleComponent->Activate();

	FVector location = BuildingMesh->GetSocketLocation("ParticleSocket");
	Camera->AudioManager->PlayAmbientSound("SubmitOrder", this, Sound, location, false);
	Camera->CameraShakeManager->CreateCameraShake("SubmitOrder", this, CannonShake, location, false, 0.0f, 1000.0f);

	int32 money = 0;

	UResourceManager* rm = Camera->ResourceManager;

	for (const FItemStruct& item : Orders[0].SellingItems) {
		FResourceStruct resource;
		resource.Type = item.Resource;

		int32 index = rm->ResourceList.Find(resource);

		rm->ResourceList[index].Stored += item.Amount;

		money += rm->ResourceList[index].Value * item.Amount;
	}

	for (const FItemStruct& item : Orders[0].BuyingItems) {
		FResourceStruct resource;
		resource.Type = item.Resource;

		int32 index = rm->ResourceList.Find(resource);

		rm->AddUniversalResource(faction, item.Resource, item.Amount);

		rm->ResourceList[index].Stored -= item.Amount;

		money -= rm->ResourceList[index].Value * item.Amount;
	}

	if (money < 0)
		rm->TakeUniversalResource(faction, rm->Money, -money, -1000000);
	else
		rm->AddUniversalResource(faction, rm->Money, money);

	ClearOrder();
}

void ATrader::ReturnResource(class ACitizen* Citizen)
{
	for (int32 i = 0; i < Orders[0].SellingItems.Num(); i++) {
		if (Orders[0].SellingItems[i].Stored == 0)
			continue;

		TMap<TSubclassOf<class ABuilding>, int32> buildings = Camera->ResourceManager->GetBuildings(Orders[0].SellingItems[i].Resource);

		ABuilding* target = nullptr;

		int32 amount = FMath::Clamp(Orders[0].SellingItems[i].Stored, 0, 10);

		for (auto& element : buildings) {
			TArray<ABuilding*> foundBuildings = Camera->ResourceManager->GetBuildingsOfClass(Camera->ConquestManager->GetFaction(FactionName), element.Key);

			for (ABuilding* building : foundBuildings) {
				FItemStruct itemStruct;
				itemStruct.Resource = Orders[0].SellingItems[i].Resource;

				int32 index = building->Storage.Find(itemStruct);

				if (building->Storage[index].Amount + amount > Camera->ResourceManager->GetBuildingCapacity(building, itemStruct.Resource))
					continue;

				if (target == nullptr) {
					target = building;

					continue;
				}

				double magnitude = Citizen->AIController->GetClosestActor(400.0f, Camera->GetTargetActorLocation(Citizen), target->GetActorLocation(), building->GetActorLocation());

				if (magnitude <= 0.0f)
					continue;

				target = building;
			}
		}

		Orders[0].SellingItems[i].Stored -= amount;

		if (target != nullptr) {
			Citizen->Carry(Orders[0].SellingItems[i].Resource->GetDefaultObject<AResource>(), amount, target);

			return;
		}
		else
			Orders[0].SellingItems[i].Stored = 0;
	}

	ClearOrder();
}

void ATrader::ClearOrder()
{
	if (IsValid(Orders[0].OrderWidget))
		Orders[0].OrderWidget->RemoveFromParent();

	bool bRefresh = false;

	if (Orders[0].bRepeat && !Orders[0].bCancelled) {
		for (int32 i = 0; i < Orders[0].SellingItems.Num(); i++)
			Orders[0].SellingItems[i].Stored = 0;

		SetNewOrder(Orders[0]);

		if (Camera->WidgetComponent->IsAttachedTo(GetRootComponent()))
			bRefresh = true;
	}

	Orders.RemoveAt(0);

	if (bRefresh)
		Camera->DisplayInteract(this);

	if (Orders.Num() > 0) {
		for (ACitizen* citizen : GetCitizensAtBuilding()) {
			if (Orders[0].bCancelled)
				ReturnResource(citizen);
			else
				CheckStored(citizen, Orders[0].SellingItems);
		}
	}
}

void ATrader::SetNewOrder(FQueueStruct Order)
{
	Orders.Add(Order);

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	for (const FItemStruct& items : Order.SellingItems)
		Camera->ResourceManager->AddCommittedResource(faction, items.Resource, items.Amount);

	if (Orders.Num() != 1)
		return;

	TArray<ACitizen*> citizens = GetCitizensAtBuilding();
	bool bInstantOrder = false;

	for (ACitizen* citizen : citizens)
		bInstantOrder = CheckStored(citizen, Orders[0].SellingItems);

	if (bInstantOrder)
		SubmitOrder();
}

void ATrader::SetOrderWidget(int32 index, UWidget* Widget)
{
	Orders[index].OrderWidget = Widget;
}

void ATrader::SetOrderCancelled(int32 index, bool bCancel)
{
	Orders[index].bCancelled = bCancel;

	UResourceManager* rm = Camera->ResourceManager;

	FFactionStruct* faction = Camera->ConquestManager->GetFaction(FactionName);

	for (const FItemStruct& items : Orders[index].SellingItems)
		rm->TakeCommittedResource(faction, items.Resource, items.Amount - items.Stored);

	for (ACitizen* Citizen : GetOccupied())
		Citizen->AIController->AIMoveTo(this);
}