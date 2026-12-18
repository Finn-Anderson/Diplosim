#pragma once

#include "CoreMinimal.h"
#include "Universal/DiplosimUniversalTypes.h"
#include "GameFramework/Actor.h"
#include "Projectile.generated.h"

UCLASS()
class DIPLOSIM_API AProjectile : public AActor
{
	GENERATED_BODY()
	
public:	
	AProjectile();

	void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Mesh")
		class UStaticMeshComponent* ProjectileMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		class UProjectileMovementComponent* ProjectileMovementComponent;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		class UNiagaraSystem* TrailSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		class UNiagaraSystem* ExplosionSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera Shake")
		TSubclassOf<class UCameraShakeBase> Shake;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera Shake")
		TSubclassOf<class UCameraShakeBase> MovementShake;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		int32 Damage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		int32 Radius;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		bool bExplode;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		bool bDamageFallOff;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		TMap<EHappinessType, int32> HappinessModifier;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		class USoundBase* TravelSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		class USoundBase* SpawnSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
		class USoundBase* ExplodeSound;

	UPROPERTY()
		FString FactionName;

	UPROPERTY()
		float Timer;

	UPROPERTY()
		FRotator RotationAmount;

	void SetOwnerAndColour(AActor* Launcher);

	void SpawnNiagaraSystems(bool bColourTrail = false);

	void SetRotationAmount(FRotator Rotation);

protected:
	void BeginPlay() override;

private:
	void OnHit(AActor* Actor, UActorComponent* Component, int32 Instance);

	void Explode(class ACamera* Camera);

	void HitActor(class ACamera* Camera, AActor* Actor);

	FRotator CurrentRotation;

	FLinearColor* Colour;
};
