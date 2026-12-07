#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ArtefactBase.generated.h"

// Network-safe enum for the 5 fixed slots plus an empty state (None)
UENUM(BlueprintType)
enum class EArtefactPosition : uint8
{
	Forward   UMETA(DisplayName = "Forward"),
	Left      UMETA(DisplayName = "Left"),
	Right     UMETA(DisplayName = "Right"),
	Up        UMETA(DisplayName = "Up"),
	Down      UMETA(DisplayName = "Down"),
	None      UMETA(DisplayName = "None")
};

UCLASS()
class ARTEFACTJUGGLE_API AArtefactBase : public AActor
{
	GENERATED_BODY()

public:
	AArtefactBase();

protected:
	virtual void BeginPlay() override;

	// Automatically called on clients when CurrentPosition replicates, and manually called on the server
	UFUNCTION()
	void OnRep_CurrentPosition();

	// Central helper function that updates collision and movement replication based on CurrentPosition
	void UpdateStateConfiguration();

public:
	virtual void Tick(float DeltaTime) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Server-authoritative setter: Call this whenever the artefact changes state (picked up, moved slot, or dropped)
	UFUNCTION(BlueprintCallable, Category = "Artefact|State")
	void SetArtefactPosition(EArtefactPosition NewPosition);

	UFUNCTION(BlueprintPure, Category = "Artefact|State")
	EArtefactPosition GetArtefactPosition() const { return CurrentPosition; }

	// Broadcasts an instant teleport to all clients when dropped so spectators don't see uneven network smoothing
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_OnDropped(AActor* DroppingPlayer, FVector DropLocation, FRotator DropRotation);

protected:
	// Replicated state variable. Only modified via SetArtefactPosition on the server.
	UPROPERTY(ReplicatedUsing = OnRep_CurrentPosition, BlueprintReadOnly, Category = "Artefact|State")
	EArtefactPosition CurrentPosition;

public:
	// The physical mesh visible in the world
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Artefact|Components")
	UStaticMeshComponent* ArtefactMesh;

	// Multiplier applied to the carrier's Max Walk Speed while holding this artefact (< 1.0 = slower, > 1.0 = faster)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float MovementSpeedMultiplier = 1.0f;

	// Multiplier applied to the carrier's Rotation Rate while holding this artefact and moving on the ground (< 1.0 = slower turn, > 1.0 = faster turn)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float RotationRateMultiplier = 1.0f;

	// Multiplier applied to this artefacts gravity while this artefact is falling (< 1.0 = floatier, > 1.0 = falls faster)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float GravityMultiplier = 1.0f;

	// Multiplier applied to the carrier's Gravity Scale while holding this artefact (< 1.0 = floatier, > 1.0 = falls faster)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float PlayerGravityMultiplier = 1.0f;

	// Multiplier applied to the carrier's Rotation Rate while in mid-air (0.0 = no turning, 720 = fastest possible turn)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.0", ClampMax = "720.0"))
	float JumpRotationRateMultiplier = 0.0f;

	// The number to replace the carrier's Air Control value while holding this artefact (0.01 minimum, 1.0 maximum)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float AirControlMultiplier = 0.01f;

};