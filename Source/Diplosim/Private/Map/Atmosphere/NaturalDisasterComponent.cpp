#include "Map/Atmosphere/NaturalDisasterComponent.h"

#include "GameFramework/ProjectileMovementComponent.h"
#include "Camera/CameraShakeSourceComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"

#include "Buildings/Building.h"
#include "Buildings/Work/Work.h"
#include "Map/Grid.h"
#include "Map/AIVisualiser.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Player/Managers/DiplosimTimerManager.h"
#include "Universal/Resource.h"
#include "Universal/HealthComponent.h"
#include "Universal/Projectile.h"

UNaturalDisasterComponent::UNaturalDisasterComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	Grid = nullptr;

	ResetDisasterChance();

	Frequency = 1.0f;
	Intensity = 1.0f;

	VolcanoTimer = 0.0f;

	bRedSun = false;
	VolcanoMagnitude = 0.0f;

	DisasterTally = 0;
	
	EarthquakeShake = nullptr;
	VolcanoShake = nullptr;
}

bool UNaturalDisasterComponent::ShouldCreateDisaster()
{
	float chance = Grid->Camera->Stream.FRandRange(0.0f, 100.0f);

	if (DisasterChance <= chance)
		return false;

	return true;
}

void UNaturalDisasterComponent::IncrementDisasterChance()
{
	DisasterChance += 0.02f * Frequency;

	if (!ShouldCreateDisaster())
		return;

	float magnitude = Grid->Camera->Stream.FRandRange(1.0f, 5.0f) * Intensity;

	int32 type = Grid->Camera->Stream.RandRange(0, VolcanicRockClass != nullptr && VolcanoMagnitude != -1.0f ? 3 : 2);
	FString text = "";

	if (type == 0) {
		GenerateEarthquake(magnitude);
		text = "Earthquake";
	}
	else if (type == 1) {
		GeneratePurifier(magnitude);
		text = "Purifier";
	}
	else if (type == 2) {
		GenerateRedSun(magnitude);
		text = "Red Sun";
	}
	else {
		GenerateVolcano(magnitude);

		text = "Volcano";
	}

	DisasterTally++;

	Grid->Camera->ShowEvent("Natural Disaster", text);

	ResetDisasterChance();
}

void UNaturalDisasterComponent::ResetDisasterChance()
{
	DisasterChance = 0.0f;
}

void UNaturalDisasterComponent::GenerateNDShakesAndSounds(FString Type, TArray<FVector> Points, float Range)
{
	int32 count = 0;
	for (const FVector& point : Points) {
		UAudioComponent* audio = NewObject<UAudioComponent>(this, UAudioComponent::StaticClass(), FName("nd-audio-" + Type + FString::FromInt(DisasterTally) + "-" + FString::FromInt(count)));
		audio->SetupAttachment(Grid->GetRootComponent());
		audio->SetRelativeLocation(point);
		Grid->Camera->AudioManager->PlayAmbientSound(audio, Sound, 1.0f);
		if (Grid->Camera->CustomTimeDilation > 1.0f)
			audio->SetPaused(true);

		UCameraShakeSourceComponent* shake = NewObject<UCameraShakeSourceComponent>(this, UCameraShakeSourceComponent::StaticClass(), FName("nd-shake-" + Type + FString::FromInt(DisasterTally) + "-" + FString::FromInt(count)));
		shake->SetupAttachment(Grid->GetRootComponent());
		shake->SetRelativeLocation(point);
		shake->InnerAttenuationRadius = Range;
		shake->OuterAttenuationRadius = Range * 6;
		shake->StartCameraShake(Type == "earthquake" ? EarthquakeShake : VolcanoShake, Range / 500.0f, ECameraShakePlaySpace::World);

		count++;
	}
}

void UNaturalDisasterComponent::SetNDSounds(float Dilation)
{
	TArray<UAudioComponent*> components;
	Grid->GetComponents<UAudioComponent>(components);

	for (UAudioComponent* component : components) {
		if (!component->GetName().Contains("nd-audio"))
			continue;

		component->SetPaused(Dilation < 1.0f);
	}
}

void UNaturalDisasterComponent::ClearNDShakesAndSounds(FString TypeAndTally)
{
	TArray<UActorComponent*> components;
	Grid->GetComponents(components);

	for (UActorComponent* component : components) {
		if (!component->GetName().Contains("nd-") || !component->GetName().Contains(TypeAndTally))
			continue;

		if (component->IsA<UAudioComponent>())
			Cast<UAudioComponent>(component)->SetPaused(true);

		component->DestroyComponent();
	}

	if (TypeAndTally.Contains("volcano"))
		VolcanoMagnitude = 0.0f;
}

void UNaturalDisasterComponent::GenerateEarthquake(float Magnitude)
{
	float range = 500.0f * Magnitude;
	TArray<FVector> points = GetEarthquakePoints(Magnitude);

	FOverlapsStruct overlaps;
	overlaps.bBuildings = true;

	for (const FVector& point : points) {
		TArray<AActor*> actors = Grid->AIVisualiser->GetOverlaps(Grid->Camera, Grid, range, overlaps, EFactionType::Both, nullptr, point);

		for (AActor* actor : actors) {
			if (!actor->IsA<ABuilding>() || IsProtected(actor->GetActorLocation()))
				continue;

			float d = FVector::Dist(point, actor->GetActorLocation());
			int32 damage = FMath::Max(1.0f, range / (d / 10.0f));

			Cast<ABuilding>(actor)->HealthComponent->TakeHealth(damage, Grid);
		}
	}

	GenerateNDShakesAndSounds("earthquake", points, range);

	TArray<FTimerParameterStruct> params;
	Grid->Camera->TimerManager->SetParameter("earthquake" + FString::FromInt(DisasterTally), params);
	Grid->Camera->TimerManager->CreateTimer("Clear Earthquake", Grid, 10.0f, "ClearNDShakesAndSounds", params, false, true);
}

TArray<FVector> UNaturalDisasterComponent::GetEarthquakePoints(float Magnitude)
{
	auto bound = Grid->GetMapBounds();
	int32 distance = Magnitude * 5;

	int32 iX = Grid->Camera->Stream.RandRange(0, bound - 1);
	int32 iY = Grid->Camera->Stream.RandRange(0, bound - 1);

	FTileStruct start = Grid->Storage[iX][iY];

	TArray<FTileStruct> endLocations;

	for (TArray<FTileStruct>& row : Grid->Storage) {
		for (FTileStruct& tile : row) {
			if (FMath::Abs(tile.X - start.X) + FMath::Abs(tile.Y - start.Y) != distance)
				continue;

			endLocations.Add(tile);
		}
	}

	int32 chosenEnd = Grid->Camera->Stream.RandRange(0, endLocations.Num() - 1);

	FTileStruct end = endLocations[chosenEnd];

	TArray<FVector> points;

	float dist = FVector2D::Distance(FVector2D(start.X, start.Y), FVector2D(end.X, end.Y));

	FVector2D p0 = FVector2D::Zero();
	FVector2D p1 = FVector2D::Zero();
	FVector2D p2 = FVector2D::Zero();
	FVector2D p3 = FVector2D::Zero();

	if (start.Y > end.Y) {
		p0 = FVector2D(end.X, end.Y);
		p3 = FVector2D(start.X, start.Y);
	}
	else {
		p0 = FVector2D(start.X, start.Y);
		p3 = FVector2D(end.X, end.Y);
	}

	FVector2D pHalf = (p0 + p3) / 2.0f;

	float variance = dist * 0.66f;

	p1 = FVector2D(Grid->Camera->Stream.RandRange(p0.X, pHalf.X) + Grid->Camera->Stream.RandRange(-variance, variance), Grid->Camera->Stream.RandRange(p0.Y, pHalf.Y) + Grid->Camera->Stream.RandRange(-variance, variance));
	p2 = FVector2D(Grid->Camera->Stream.RandRange(pHalf.X, p3.X) + Grid->Camera->Stream.RandRange(-variance, variance), Grid->Camera->Stream.RandRange(pHalf.Y, p3.Y) + Grid->Camera->Stream.RandRange(-variance, variance));

	double t = 0.0f;

	while (t <= 1.0f) {
		FVector2D point = FMath::Pow((1 - t), 3) * p0 + 3 * FMath::Pow((1 - t), 2) * t * p1 + 3 * (1 - t) * FMath::Pow(t, 2) * p2 + FMath::Pow(t, 3) * p3;

		int32 px = FMath::Clamp(point.X + (bound / 2), 0, bound - 1);
		int32 py = FMath::Clamp(point.Y + (bound / 2), 0, bound - 1);

		FVector pt = Grid->GetTransform(&Grid->Storage[px][py]).GetLocation();

		if (!points.Contains(pt))
			points.Add(pt);

		t += 0.02f;
	}

	return points;
}

void UNaturalDisasterComponent::GeneratePurifier(float Magnitude)
{
	int32 x = Grid->Camera->Stream.RandRange(0, Grid->Storage.Num() - 1);
	int32 y = Grid->Camera->Stream.RandRange(0, Grid->Storage[x].Num() - 1);

	FRotator rotation;
	rotation.Yaw = Grid->Camera->Stream.RandRange(0, 359);
	rotation.Pitch = Grid->Camera->Stream.RandRange(-90, -30);

	FVector location = Grid->GetTransform(&Grid->Storage[x][y]).GetLocation() - (rotation.Vector() * 10000.0f);

	AProjectile* projectile = GetWorld()->SpawnActor<AProjectile>(PurifierClass, location, rotation);
	projectile->ProjectileMesh->SetRelativeScale3D(FVector(Magnitude));
	projectile->SetOwnerAndColour(Grid->Camera);
	projectile->SpawnNiagaraSystems();
	projectile->Radius *= Magnitude;
}

void UNaturalDisasterComponent::GenerateRedSun(float Magnitude)
{
	bRedSun = true;

	AlterSunGradually(0.15f, -0.02f);

	if (Grid->Camera->TimerManager->DoesTimerExist("RedSun", Grid))
		Grid->Camera->TimerManager->UpdateTimerLength("RedSun", Grid, Grid->Camera->TimerManager->FindTimer("RedSun", Grid)->Target + 120.0f * Magnitude);
	else
		Grid->Camera->TimerManager->CreateTimer("RedSun", Grid, 120.0f * Magnitude, "CancelRedSun", {}, false, true);
}

void UNaturalDisasterComponent::AlterSunGradually(float Target, float Increment)
{
	FLinearColor colour = Grid->AtmosphereComponent->Sun->GetLightColor();

	colour.G = FMath::Clamp(colour.G + Increment, 0.15f, 1.0f);
	colour.B = FMath::Clamp(colour.B + Increment, 0.15f, 1.0f);

	Grid->AtmosphereComponent->Sun->SetLightColor(colour);
	Grid->AtmosphereComponent->Moon->SetLightColor(colour);

	if (colour.G == Target)
		return;

	TArray<FTimerParameterStruct> params;
	Grid->Camera->TimerManager->SetParameter(Target, params);
	Grid->Camera->TimerManager->SetParameter(Increment, params);
	Grid->Camera->TimerManager->CreateTimer("AlterSunGradually", Grid, 0.02f, "AlterSunGradually", params, false, true);
}

void UNaturalDisasterComponent::CancelRedSun()
{
	bRedSun = false;

	AlterSunGradually(1.0f, 0.02f);
}

void UNaturalDisasterComponent::GenerateVolcano(float Magnitude)
{
	VolcanoMagnitude = Magnitude;
	float range = 500.0f * Magnitude;

	Grid->SetLavaSpawnrate(Magnitude);

	GenerateNDShakesAndSounds("volcano", Grid->LavaSpawnLocations, range);

	if (Grid->Camera->TimerManager->DoesTimerExist("GenerateVolcanicRock", Grid))
		return;

	VolcanoTimer = 10.0f * Magnitude;
	float time = Grid->Camera->Stream.FRandRange(5.0f / (Magnitude / 2.0f), 25.0f / (Magnitude / 2.0f));
	VolcanoTimer -= time;

	TArray<FTimerParameterStruct> params;
	Grid->Camera->TimerManager->SetParameter(Magnitude, params);
	Grid->Camera->TimerManager->SetParameter("volcano" + FString::FromInt(DisasterTally), params);
	Grid->Camera->TimerManager->CreateTimer("GenerateVolcanicRock", Grid, time, "GenerateVolcanicRock", params, false, true);
}

void UNaturalDisasterComponent::GenerateVolcanicRock(float Magnitude, FString TypeAndTally)
{
	int32 index = Grid->Camera->Stream.RandRange(0, Grid->LavaSpawnLocations.Num() - 1);
	FVector location = Grid->LavaSpawnLocations[index];

	FRotator rotation;
	rotation.Yaw = Grid->Camera->Stream.RandRange(0, 359);
	rotation.Pitch = Grid->Camera->Stream.RandRange(50, 80);

	UProjectileMovementComponent* projectileMovement = VolcanicRockClass->GetDefaultObject<AProjectile>()->ProjectileMovementComponent;
	projectileMovement->MaxSpeed = 6000;
	projectileMovement->InitialSpeed = Grid->Camera->Stream.RandRange(1000, 2000);

	AProjectile* projectile = GetWorld()->SpawnActor<AProjectile>(VolcanicRockClass, location, rotation);
	projectile->ProjectileMesh->SetRelativeScale3D(FVector(Magnitude));
	projectile->SetOwnerAndColour(Grid->Camera);
	projectile->SpawnNiagaraSystems();
	projectile->Radius *= Magnitude;
	projectile->SetRotationAmount(FRotator(Grid->Camera->Stream.FRandRange(0.0f, 5.0f), Grid->Camera->Stream.FRandRange(0.0f, 5.0f), Grid->Camera->Stream.FRandRange(0.0f, 5.0f)));

	float chance = Grid->Camera->Stream.FRandRange(0.0f + VolcanoTimer, 100.0f + VolcanoTimer);
	if (chance <= 0.0f) {
		ClearNDShakesAndSounds(TypeAndTally);
		Grid->SetLavaSpawnrate(1.0f);

		return;
	}

	float time = Grid->Camera->Stream.FRandRange(5.0f / (Magnitude / 2.0f), 25.0f / (Magnitude / 2.0f));
	VolcanoTimer -= time;

	TArray<FTimerParameterStruct> params;
	Grid->Camera->TimerManager->SetParameter(Magnitude, params);
	Grid->Camera->TimerManager->SetParameter(TypeAndTally, params);
	Grid->Camera->TimerManager->CreateTimer("GenerateVolcanicRock", Grid, time, "GenerateVolcanicRock", params, false, true);
}

bool UNaturalDisasterComponent::IsProtected(FVector Location)
{
	for (FFactionStruct& faction : Grid->Camera->ConquestManager->Factions) {
		for (ABuilding* building : faction.Buildings) {
			if (!building->IsA<AWork>() || Cast<AWork>(building)->ForcefieldRange == 0 || !building->ParticleComponent->IsActive())
				continue;

			double distance = FVector::Dist(building->GetActorLocation(), Location);

			if (distance <= Cast<AWork>(building)->ForcefieldRange) {
				if (faction.Name == Grid->Camera->ColonyName)
					Grid->Camera->UnlockAchievement("EggOMatic");

				return true;
			}
		}
	}

	return false;
}