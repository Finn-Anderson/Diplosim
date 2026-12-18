#include "AI/Bird.h"

#include "GameFramework/ProjectileMovementComponent.h"

#include "AI/AIMovementComponent.h"
#include "Map/Grid.h"
#include "Map/Atmosphere/AtmosphereComponent.h"
#include "Player/Camera.h"
#include "Player/Managers/AudioManager.h"
#include "Player/Managers/DiplosimTimerManager.h"
#include "Universal/AttackComponent.h"
#include "Universal/Projectile.h"
#include "Universal/HealthComponent.h"

ABird::ABird()
{

}

void ABird::SetupAI(FFactionStruct* Faction)
{
	Super::SetupAI(Faction);

	Camera->TimerManager->CreateTimer("Poo", this, GetPooTimer(), "Poo", {}, false, true);
}

void ABird::Poo()
{
	FVector startLoc = MovementComponent->Transform.GetLocation();
	FVector velocity = MovementComponent->Velocity + FVector(0.0f, 0.0f, -100.0f);

	AProjectile* projectile = GetWorld()->SpawnActor<AProjectile>(AttackComponent->ProjectileClass, startLoc, velocity.Rotation());
	projectile->SetOwnerAndColour(this);
	projectile->SpawnNiagaraSystems();
	projectile->ProjectileMovementComponent->Velocity = velocity;

	Camera->TimerManager->CreateTimer("Poo", this, GetPooTimer(), "Poo", {}, false, true);
}

int32 ABird::GetPooTimer()
{
	int32 timeToCompleteDay = Camera->Grid->AtmosphereComponent->GetTimeToCompleteDay();

	return Camera->Stream.RandRange(timeToCompleteDay / 8, timeToCompleteDay / 4);
}