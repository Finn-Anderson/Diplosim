#include "Map/Atmosphere/AtmosphereComponent.h"

#include "Engine/DirectionalLight.h"
#include "Components/SkyLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"

#include "AI/DiplosimAIController.h"
#include "AI/Citizen/Citizen.h"
#include "Buildings/Building.h"
#include "Map/Grid.h"
#include "Map/Resources/Vegetation.h"
#include "Map/Atmosphere/Clouds.h"
#include "Map/Atmosphere/NaturalDisasterComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/CitizenManager.h"
#include "Player/Managers/DiplosimTimerManager.h"
#include "Player/Managers/ResourceManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Player/Managers/EventsManager.h"
#include "Player/Managers/PoliceManager.h"
#include "Universal/DiplosimUserSettings.h"
#include "Universal/HealthComponent.h"

UAtmosphereComponent::UAtmosphereComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetComponentTickInterval(1.0f/24.0f);

	Speed = 0.0125f;

	Skybox = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Skybox"));
	Skybox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Skybox->SetRelativeScale3D(FVector(1000.0f, 1000.0f, 1000.0f));
	Skybox->SetCastShadow(false);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SetRealTimeCaptureEnabled(true);
	SkyLight->SetCastShadows(false);
	SkyLight->SetIntensity(1.5f);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-15.0f, 15.0f, 0.0f));
	Sun->SetDynamicShadowDistanceMovableLight(40000.0f);
	Sun->SetCascadeDistributionExponent(3.0f);
	Sun->SetCascadeTransitionFraction(0.3f);
	Sun->SetAtmosphereSunLightIndex(0);
	Sun->SetShadowSlopeBias(1.0f);
	Sun->SetShadowBias(1.0f);
	Sun->SetCastShadows(true);
	Sun->SetUseTemperature(true);
	Sun->SetTemperature(5000.0f);
	Sun->SetEnableLightShaftBloom(true);
	Sun->SetBloomMaxBrightness(0.5f);
	Sun->ForwardShadingPriority = 0;

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetMobility(EComponentMobility::Movable);
	Moon->SetRelativeRotation(FRotator(15.0f, 195.0f, 0.0f));
	Moon->SetDynamicShadowDistanceMovableLight(40000.0f);
	Moon->SetCascadeDistributionExponent(3.0f);
	Moon->SetCascadeTransitionFraction(0.3f);
	Moon->SetAtmosphereSunLightIndex(1);
	Moon->SetShadowSlopeBias(1.0f);
	Moon->SetShadowBias(1.0f);
	Moon->SetCastShadows(false);
	Moon->SetIntensity(0.5f);
	Moon->SetUseTemperature(true);
	Moon->SetTemperature(5000.0f);
	Moon->SetEnableLightShaftBloom(false);
	Moon->SetBloomMaxBrightness(0.5f);
	Moon->ForwardShadingPriority = 1;

	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetMultiScatteringFactor(4.0f);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetFogDensity(0.02f);
	Fog->SetVolumetricFog(true);
	Fog->SetVolumetricFogDistance(10000.0f);
	Fog->SetVolumetricFogExtinctionScale(4.0f);
	Fog->SetVolumetricFogDistance(20000.0f);

	Clouds = CreateDefaultSubobject<UCloudComponent>(TEXT("Clouds"));

	WindComponent = CreateDefaultSubobject<UNiagaraComponent>(TEXT("WindComponent"));
	WindComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 2500.0f));
	WindComponent->bAutoActivate = true;

	NaturalDisasterComponent = CreateDefaultSubobject<UNaturalDisasterComponent>(TEXT("NaturalDisasterComponent"));

	WindSpeed = 20;
	TargetWindSpeed = WindSpeed;
	WindRotation = FRotator(0.0f);

	Grid = nullptr; 
	WindCollection = nullptr; 
	LightningSystem = FireSystem = nullptr;
	LightningSound = nullptr;
}

void UAtmosphereComponent::BeginPlay()
{
	Super::BeginPlay();

	Grid = Cast<AGrid>(GetOwner());

	Clouds->Grid = Grid;
	Clouds->NaturalDisasterComponent = NaturalDisasterComponent;

	NaturalDisasterComponent->Grid = Grid;

	UDiplosimUserSettings* settings = UDiplosimUserSettings::GetDiplosimUserSettings();
	settings->Atmosphere = this;

	if (!settings->GetRenderWind())
		WindComponent->Deactivate();

	Fog->SetVolumetricFog(settings->GetVolumetricFog());

	Sun->SetIntensity(settings->GetSunBrightness());
	Moon->SetIntensity(settings->GetMoonBrightness());
	SkyLight->SetIntensity(settings->GetSkyLightBrightness());

	Sun->SetDynamicShadowDistanceMovableLight(settings->GetShadowDistance());
	Moon->SetDynamicShadowDistanceMovableLight(settings->GetShadowDistance());

	float lightShaftIntensity = 0.0f;

	if (settings->GetLightShafts())
		lightShaftIntensity = 0.5f;

	Sun->SetBloomMaxBrightness(lightShaftIntensity);
	Moon->SetBloomMaxBrightness(lightShaftIntensity);
}

void UAtmosphereComponent::TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!IsValid(Grid) || Grid->Camera->CustomTimeDilation > 1.0f || DeltaTime < 0.001f || DeltaTime > 1.0f)
		return;

	Clouds->TickCloud(DeltaTime);

	if (Grid->Camera->Start)
		return;

	Sun->AddLocalRotation(FRotator(-Speed, Speed, 0.0f));
	Moon->AddLocalRotation(FRotator(Speed, Speed, 0.0f));

	int32 hour = FMath::Abs(FMath::FloorToInt(24.0f / 360.0f * (Moon->GetRelativeRotation().Yaw + 180.0f))) - 18;

	if (hour < 0)
		hour += 24;

	if (Calendar.Hour != hour && (hour == 6 || hour == 18)) {
		for (FFactionStruct& faction : Grid->Camera->ConquestManager->Factions)
			for (ABuilding* building : faction.Buildings)
				building->SetLights(hour);

		if (hour == 18) {
			Sun->SetCastShadows(false);
			Sun->SetEnableLightShaftBloom(false);

			Moon->SetCastShadows(true);
			Moon->SetEnableLightShaftBloom(true);
		}
		else {
			Sun->SetCastShadows(true);
			Sun->SetEnableLightShaftBloom(true);

			Moon->SetCastShadows(false);
			Moon->SetEnableLightShaftBloom(false);
		}
	}

	if (hour != Calendar.Hour) {
		AlterWind();
		SetDisplayText(hour);

		Grid->Camera->CitizenManager->CheckWorkStatus(hour);
		Grid->Camera->CitizenManager->CheckCitizenStatus(hour);
		Grid->Camera->CitizenManager->IssuePensions(hour);

		Grid->Camera->PoliceManager->CalculateVandalism();
		Grid->Camera->PoliceManager->ItterateThroughSentences();

		if (hour == 6)
			Grid->Camera->CitizenManager->CheckUpkeepCosts();

		Grid->Camera->ResourceManager->SetTrendOnHour(hour);

		Grid->Camera->ConquestManager->ComputeAI();

		NaturalDisasterComponent->IncrementDisasterChance();
	}
}

void UAtmosphereComponent::AlterWind()
{
	int32 yaw = Grid->Camera->Stream.RandRange(-45, 45);
	WindRotation = FRotator(0.0f, WindRotation.Yaw + yaw, 0.0f);
	WindRotation.Normalize();

	if (Grid->Camera->Stream.RandRange(1, 10) == 10)
		TargetWindSpeed = Grid->Camera->Stream.RandRange(1, 19) * 5;

	int32 diff = FMath::Clamp(TargetWindSpeed - WindSpeed, -5, 5);
	int32 min = FMath::Max(-5 + diff, -5);
	int32 max = FMath::Min(5 + diff, 5);
	WindSpeed = FMath::Clamp(WindSpeed + Grid->Camera->Stream.RandRange(min, max), 1, 100);

	WindComponent->SetRelativeRotation(WindRotation + FRotator(0.0f, 180.0f, 0.0f));

	UMaterialParameterCollectionInstance* Instance = GetWorld()->GetParameterCollectionInstance(WindCollection);
	Instance->SetScalarParameterValue("WindSpeed", WindSpeed / 50.0f);
	Instance->SetVectorParameterValue("WindRotation", FLinearColor(WindRotation.Vector()));

	WindComponent->SetVariableFloat("SpawnRate", Grid->GetMapBounds() / 100.0f * (WindSpeed / 10.0f));

	Grid->Camera->AudioManager->AlterWindPitch(WindSpeed / 100.0f);
}

void UAtmosphereComponent::SetWindDimensions(int32 Bound)
{
	WindComponent->SetVariableVec3("Dimensions", FVector(Bound * 100.0f * 2.0f, Bound * 100.0f * 2.0f, 3000.0f));
	WindComponent->SetVariableFloat("SpawnRate", Bound / 100.0f * (WindSpeed / 10.0f));
}

void UAtmosphereComponent::SetDisplayText(int32 Hour)
{
	Calendar.Hour = Hour;

	FString period = Calendar.Period;

	if (Hour == 0)
		Calendar.NextDay();

	if (period != Calendar.Period) {
		Grid->Camera->ShowEvent("Season", Calendar.Period);

		SetSeasonAffect(Calendar.Period, 0.02f);
	}

	Grid->Camera->EventsManager->ExecuteEvent(Calendar.Period, Calendar.Days[Calendar.Index], Calendar.Hour);

	Grid->Camera->UpdateDayText();
}

int32 UAtmosphereComponent::GetTimeToCompleteDay()
{
	return 360 / (24 * FMath::Sqrt(FMath::Square(Speed) + FMath::Square(Speed)));
}

//
// Fire
//
void UAtmosphereComponent::SetOnFire(AActor* Actor, int32 Instance, bool bLoad)
{
	UNiagaraComponent* fire = nullptr;
	UStaticMesh* mesh = nullptr;

	UHealthComponent* healthComp = Actor->GetComponentByClass<UHealthComponent>();
	float time = 0.0f;

	if (Actor->IsA<AVegetation>()) {
		AVegetation* vegetation = Cast<AVegetation>(Actor);

		FTransform t;
		vegetation->ResourceHISM->GetInstanceTransform(Instance, t);

		fire = UNiagaraFunctionLibrary::SpawnSystemAttached(FireSystem, Actor->GetRootComponent(), "", t.GetLocation(), t.GetRotation().Rotator(), EAttachLocation::SnapToTarget, true, false);
		fire->SetWorldScale3D(t.GetScale3D());

		mesh = vegetation->ResourceHISM->GetStaticMesh();

		time = vegetation->OnFire(Instance);
		fire->SetVariableFloat("Opacity", vegetation->ResourceHISM->PerInstanceSMCustomData[Instance * 11 + 1]);
		fire->SetVariableFloat("Leaves", vegetation->ResourceHISM->PerInstanceSMCustomData[Instance * 11 + 10]);

		TArray<ACitizen*> workers = vegetation->RemoveWorker(nullptr, Instance);
		for (ACitizen* worker : workers)
			worker->AIController->DefaultAction();
	}
	else if (healthComp) {
		if (Actor->IsA<AAI>()) {
			healthComp->TakeHealth(1000, Actor);
		}
		else {
			time = healthComp->GetHealth();

			fire = UNiagaraFunctionLibrary::SpawnSystemAttached(FireSystem, Actor->GetRootComponent(), "", FVector::Zero(), FRotator::ZeroRotator, EAttachLocation::SnapToTarget, true, false);

			mesh = Actor->GetComponentByClass<UStaticMeshComponent>()->GetStaticMesh();

			FFactionStruct* faction = Grid->Camera->ConquestManager->GetFaction("", Actor);
			if (faction != nullptr) {
				ABuilding* building = Cast<ABuilding>(Actor);
				faction->BuildingsOnFire.Add(building);

				for (ACitizen* citizen : building->GetAllCitizens())
					if (citizen->AIController->MoveRequest.GetGoalActor() == building || building->GetCitizensAtBuilding().Contains(citizen))
						citizen->AIController->DefaultAction();
			}

			if (!bLoad) {
				healthComp->TakeHealth(25, Actor);
				time -= 25;

				Grid->Camera->TimerManager->CreateTimer("OnFire", Actor, 5.0f, "OnFire", {}, true);
			}
			else
				time -= Grid->Camera->TimerManager->GetElapsedTime("OnFire", Actor);
		}
	}

	if (IsValid(fire)) {
		UNiagaraFunctionLibrary::OverrideSystemUserVariableStaticMesh(fire, "Static Mesh", mesh);
		fire->SetVariableStaticMesh("Fire Mesh", mesh);
		fire->SetVariableFloat("Lifetime", time);

		fire->Activate();

		Grid->Camera->AudioManager->PlayAmbientSound("Fire" + Actor->GetName() + FString::FromInt(Instance), Actor, FireSound, fire->GetComponentLocation(), true, true);
	}
}

UNiagaraComponent* UAtmosphereComponent::GetFireComponent(AActor* Actor, int32 Instance)
{
	UNiagaraComponent* fireComp = nullptr;

	FString id = "OnFire";
	if (Instance != INDEX_NONE)
		id += FString::FromInt(Instance);

	if (Grid->Camera->TimerManager->FindTimer(id, Actor) == nullptr)
		return fireComp;

	if (Actor->IsA<AVegetation>()) {
		if (Instance == INDEX_NONE)
			return fireComp;

		TArray<UNiagaraComponent*> components;
		Actor->GetComponents<UNiagaraComponent>(components);

		FTransform transform;
		Cast<AVegetation>(Actor)->ResourceHISM->GetInstanceTransform(Instance, transform);

		for (UNiagaraComponent* component : components) {
			if (transform.GetLocation() != component->GetRelativeLocation())
				continue;

			fireComp = component;

			break;
		}
	}
	else {
		TArray<UNiagaraComponent*> components;
		Actor->GetComponents<UNiagaraComponent>(components);

		for (UNiagaraComponent* component : components) {
			if (component->GetAsset() != FireSystem)
				continue;

			fireComp = component;

			break;
		}
	}

	return fireComp;
}

void UAtmosphereComponent::ClearFire(AActor* Actor, int32 Instance)
{
	UNiagaraComponent* fireComp = GetFireComponent(Actor, Instance);

	if (!fireComp)
		return;

	fireComp->Deactivate();
	Grid->Camera->AudioManager->StopAmbientSound("Fire" + Actor->GetName() + FString::FromInt(Instance), Grid);
	Grid->Camera->TimerManager->RemoveTimer("Fire", Actor);
}

void UAtmosphereComponent::CreateWaterComponent(UNiagaraSystem* WaterSystem, AActor* Actor)
{
	UNiagaraComponent* water = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), WaterSystem, Actor->GetActorLocation(), Actor->GetActorRotation());
	UNiagaraFunctionLibrary::OverrideSystemUserVariableStaticMesh(water, "Static Mesh", Actor->GetComponentByClass<UStaticMeshComponent>()->GetStaticMesh());
	water->SetBoundsScale(10.0f);

	WaterComponents.Add(water, Actor);
}

//
// Seasons
//
void UAtmosphereComponent::SetSeasonAffect(FString Period, float Increment)
{
	if (Period == "Winter")
		Clouds->bSnow = true;
	else
		Clouds->bSnow = false;

	if (Increment != 1.0f) {
		TArray<FTimerParameterStruct> params;
		Grid->Camera->TimerManager->SetParameter(Period, params);
		Grid->Camera->TimerManager->SetParameter(Increment, params);
		Grid->Camera->TimerManager->CreateTimer("AlterSeasonAffectGradually", Grid, 0.02f, "AlterSeasonAffectGradually", params, true);
	}

	Clouds->UpdateSpawnedClouds();
}

void UAtmosphereComponent::AlterSeasonAffectGradually(FString Period, float Increment)
{
	FScopeLock lock(&SeasonLock);

	TArray<float> Values = { 0.0f, 0.0f, 0.0f };
	if (!Grid->HISMGround->GetCustomPrimitiveData().Data.IsEmpty()) {
		Values[0] = Grid->HISMGround->GetCustomPrimitiveData().Data[0];
		Values[1] = Grid->HISMGround->GetCustomPrimitiveData().Data[1];
		Values[2] = Grid->HISMGround->GetCustomPrimitiveData().Data[2];
	}
		
	if (Period == "Spring")
		Values[0] = FMath::Clamp(Values[0] + Increment, 0.0f, 1.0f);
	else
		Values[0] = FMath::Clamp(Values[0] - Increment, 0.0f, 1.0f);

	if (Period == "Autumn")
		Values[1] = FMath::Clamp(Values[1] + Increment, 0.0f, 1.0f);
	else
		Values[1] = FMath::Clamp(Values[1] - Increment, 0.0f, 1.0f);

	if (Period == "Winter")
		Values[2] = FMath::Clamp(Values[2] + Increment, 0.0f, 1.0f);
	else
		Values[2] = FMath::Clamp(Values[2] - Increment, 0.0f, 1.0f);

	SetSeasonValues(Values);

	Values.Remove(0.0f);
	Values.Remove(1.0f);

	if (!Values.IsEmpty())
		return;

	Grid->Camera->TimerManager->RemoveTimer("AlterSeasonAffectGradually", Grid);
}

void UAtmosphereComponent::SetSeasonValues(TArray<float> Values)
{
	TArray<UInstancedStaticMeshComponent*> hisms;
	hisms.Add(Grid->HISMGround);
	hisms.Add(Grid->HISMRampGround);

	for (FResourceHISMStruct& resourceStruct : Grid->TreeStruct)
		hisms.Add(resourceStruct.Resource->ResourceHISM);

	for (FResourceHISMStruct resourceStruct : Grid->FlowerStruct)
		hisms.Add(resourceStruct.Resource->ResourceHISM);

	for (UInstancedStaticMeshComponent* hism : hisms) {
		hism->SetCustomPrimitiveDataFloat(0, Values[0]);
		hism->SetCustomPrimitiveDataFloat(1, Values[1]);
		hism->SetCustomPrimitiveDataFloat(2, Values[2]);
	}
}

void UAtmosphereComponent::SpawnLightning(FVector StartLocation, FVector EndLocation, bool bFire)
{
	UNiagaraComponent* lightning = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), LightningSystem, FVector::Zero(), FRotator::ZeroRotator, FVector(1.0f), true, false);
	lightning->SetVariableVec3(TEXT("StartLocation"), StartLocation);
	lightning->SetVariableVec3(TEXT("EndLocation"), EndLocation);
	lightning->Activate();

	UDiplosimUserSettings* settings = UDiplosimUserSettings::GetDiplosimUserSettings();
	Grid->Camera->AudioManager->PlayAmbientSound("Lightning", Grid, LightningSound, EndLocation, false);

	if (!bFire)
		return;

	TArray<FHitResult> hits;

	FCollisionQueryParams params;
	params.AddIgnoredActor(Grid);

	if (GetWorld()->SweepMultiByChannel(hits, EndLocation, EndLocation + FVector(0.0f, 0.0f, 300.0f), FQuat(0.0f), ECC_Visibility, FCollisionShape::MakeBox(FVector(50.0f, 50.0f, 100.0f)), params)) {
		for (const FHitResult& hit : hits) {
			if (NaturalDisasterComponent->IsProtected(hit.GetActor()->GetActorLocation()))
				continue;

			SetOnFire(hit.GetActor(), hit.Item);
		}
	}
}