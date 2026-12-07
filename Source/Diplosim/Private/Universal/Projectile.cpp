#include "Universal/Projectile.h"

#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "Components/SphereComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"

#include "AI/AI.h"
#include "AI/AIMovementComponent.h"
#include "AI/Enemy.h"
#include "AI/Citizen/Citizen.h"
#include "AI/Citizen/Components/HappinessComponent.h"
#include "Buildings/Work/Defence/Tower.h"
#include "Map/Grid.h"
#include "Map/AIVisualiser.h"
#include "Map/AIInstancedStaticMeshComponent.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Map/Atmosphere/NaturalDisasterComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/CameraShakeManager.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/ConquestManager.h"
#include "Universal/AttackComponent.h"
#include "Universal/HealthComponent.h"
#include "Universal/DiplosimUserSettings.h"

AProjectile::AProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	SetActorTickInterval(1/60.0f);

	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AIMesh"));
	ProjectileMesh->SetCollisionObjectType(ECollisionChannel::ECC_PhysicsBody);
	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	ProjectileMesh->bCastDynamicShadow = true;
	ProjectileMesh->CastShadow = true;

	RootComponent = ProjectileMesh;

    ProjectileMovementComponent = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovementComponent"));
    ProjectileMovementComponent->SetUpdatedComponent(ProjectileMesh);
    ProjectileMovementComponent->bRotationFollowsVelocity = true;
	ProjectileMovementComponent->InitialSpeed = 600.0f;
    ProjectileMovementComponent->MaxSpeed = 600.0f;

	AudioComponent = CreateDefaultSubobject<UAudioComponent>(TEXT("AudioComponent"));
	AudioComponent->SetupAttachment(ProjectileMesh);
	AudioComponent->PitchModulationMin = 0.9f;
	AudioComponent->PitchModulationMax = 1.1f;
	AudioComponent->bAutoDestroy = false;

	Damage = 10;
	Radius = 150.0f;

	bExplode = false;
	bDamageFallOff = true;
	Colour = nullptr;

	FactionName = "";
	Timer = 0.0f;
	RotationAmount = FRotator::ZeroRotator;
	CurrentRotation = FRotator::ZeroRotator;
}

void AProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	FRotator rotation = RotationAmount * DeltaTime;
	CurrentRotation += RotationAmount;
	CurrentRotation.Normalize();
	ProjectileMesh->SetCustomPrimitiveDataVector3(0, FVector(CurrentRotation.Roll, CurrentRotation.Pitch, CurrentRotation.Yaw));

	if (DeltaTime < 0.001f || DeltaTime > 1.0f)
		return;

	FHitResult hit;
	FVector size = ProjectileMesh->GetStaticMesh()->GetBounds().GetBox().GetSize() / 2.0f * ProjectileMesh->GetRelativeScale3D();

	if (GetWorld()->SweepSingleByChannel(hit, GetActorLocation(), GetActorLocation(), (ProjectileMesh->GetRelativeRotation() + FRotator(90.0f, 0.0f, 0.0f)).Quaternion(), ECC_Pawn, FCollisionShape::MakeCapsule(size.Z, size.X)))
		OnHit(hit.GetActor(), hit.GetComponent(), hit.Item); 

	if (IsValid(MovementShake))
		UGameplayStatics::GetPlayerController(GetWorld(), 0)->GetPawn<ACamera>()->CameraShakeManager->CreateCameraShake("MovementShake" + FString::SanitizeFloat(GetWorld()->GetRealTimeSeconds()) + GetName(), this, MovementShake, GetActorLocation(), 0.0f, Radius * 6);

	Timer += DeltaTime;
	if (Timer > 60.0f)
		Destroy();
}

void AProjectile::SetOwnerAndColour(AActor* Launcher)
{
	SetOwner(Launcher);

	if (GetOwner()->IsA<ATower>())
		Colour = &Cast<ATower>(GetOwner())->ChosenColour;
	else if (GetOwner()->IsA<AEnemy>())
		Colour = &Cast<AEnemy>(GetOwner())->Colour;
}

void AProjectile::SpawnNiagaraSystems(bool bColourTrail)
{
	UNiagaraComponent* trail = nullptr;

	if (TrailSystem)
		trail = UNiagaraFunctionLibrary::SpawnSystemAttached(TrailSystem, ProjectileMesh, FName("Trail1"), FVector(0.0f), FRotator(0.0f), EAttachLocation::Type::KeepRelativeOffset, true);

	if (Colour == nullptr)
		return;

	ProjectileMesh->SetCustomPrimitiveDataFloat(0, Colour->R);
	ProjectileMesh->SetCustomPrimitiveDataFloat(1, Colour->G);
	ProjectileMesh->SetCustomPrimitiveDataFloat(2, Colour->B);

	if (TrailSystem && bColourTrail)
		trail->SetVariableLinearColor(TEXT("Colour"), *Colour);
}

void AProjectile::SetRotationAmount(FRotator Rotation)
{
	RotationAmount = Rotation;
}

void AProjectile::OnHit(AActor* Actor, UActorComponent* Component, int32 Instance)
{
	APlayerController* PController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	ACamera* camera = PController->GetPawn<ACamera>();

	AAI* ai = camera->Grid->AIVisualiser->GetHISMAI(camera, Cast<UAIInstancedStaticMeshComponent>(Component), Instance);

	if (Actor->GetClass() == GetOwner()->GetClass() || (IsValid(ai) && ai->GetClass() == GetOwner()->GetClass()))
		return;

	if (bExplode)
		Explode(camera);
	else if (Component->IsA<UAIInstancedStaticMeshComponent>())
		HitActor(camera, ai);

	Destroy();
}

void AProjectile::Explode(ACamera* Camera)
{
	FFactionStruct* faction = Camera->ConquestManager->GetFaction("", GetOwner());
	EFactionType type = EFactionType::Both;
	if (faction != nullptr)
		type = EFactionType::Different;

	FOverlapsStruct overlaps;
	overlaps.GetEverythingWithHealth();

	TArray<AActor*> actors = Camera->Grid->AIVisualiser->GetOverlaps(Camera, GetOwner(), Radius, overlaps, type, faction, GetActorLocation());

	for (AActor* actor : actors) {
		if (GetOwner()->IsA<ACamera>() && Camera->Grid->AtmosphereComponent->NaturalDisasterComponent->IsProtected(Camera->GetTargetActorLocation(actor)))
			continue;

		HitActor(Camera, actor);
	}

	UNiagaraComponent* explosion = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ExplosionSystem, GetActorLocation());
	if (Colour != nullptr)
		explosion->SetVariableLinearColor(TEXT("Colour"), *Colour);

	explosion->SetVariableFloat(TEXT("Scale"), ProjectileMesh->GetRelativeScale3D().X);

	UGameplayStatics::PlaySoundAtLocation(GetWorld(), AudioComponent->GetSound(), GetActorLocation(), Camera->Settings->GetMasterVolume() * Camera->Settings->GetAmbientVolume());

	Camera->CameraShakeManager->CreateCameraShake("Explode" + FString::SanitizeFloat(GetWorld()->GetRealTimeSeconds()) + GetName(), Camera->Grid, Shake, GetActorLocation(), 0.0f, Radius * 6);
}

void AProjectile::HitActor(ACamera* Camera, AActor* Actor)
{
	if (!IsValid(Actor) || Camera->ConquestManager->GetFactionFromActor(Actor).Name == FactionName)
		return;

	USoundBase* sound = nullptr;
	float multiplier = 1.0f;
	UAttackComponent* attackComponent = GetOwner()->FindComponentByClass<UAttackComponent>();

	if (attackComponent) {
		sound = attackComponent->OnHitSound;
		multiplier = attackComponent->DamageMultiplier;
	}

	UHealthComponent* healthComponent = Actor->GetComponentByClass<UHealthComponent>();

	if (!healthComponent) {
		if (Damage == 0)
			Camera->AudioManager->PlayAmbientSound(healthComponent->HitAudioComponent, sound);

		return;
	}

	if (Actor->IsA<ACitizen>())
		for (auto& element : HappinessModifier)
			Cast<ACitizen>(Actor)->HappinessComponent->SetDecayingHappiness(element.Key, element.Value);

	float dmg = Damage;
	if (bDamageFallOff) {
		float distance = FVector::Dist(GetActorLocation(), Camera->GetTargetActorLocation(Actor));

		dmg /= FMath::Pow(FMath::LogX(50.0f, distance), 5.0f);
	}

	healthComponent->TakeHealth(dmg * multiplier, GetOwner(), sound);
}