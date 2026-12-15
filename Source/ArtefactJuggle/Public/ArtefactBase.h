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

// Defines how the artefact behaves physically when placed in the world (CurrentPosition == None)
UENUM(BlueprintType)
enum class EArtefactPhysicsBehaviour : uint8
{
	StandSteady        UMETA(DisplayName = "Stand Steady", ToolTip = "Stands upright on the ground, obeys gravity but can't topple (no X, Y rotation). Has high angular damping. Isn't supposed to be possible to push by the player."),
	SimulatePhysics    UMETA(DisplayName = "Simulate Physics", ToolTip = "Full physics simulation; can roll/tumble and tip over edges, and be pushed by the player."),
	HoverStatic        UMETA(DisplayName = "Hover Static", ToolTip = "Hovers completely still in the air where placed without physics or gravity. Cannot be moved at all by forces."),
	HoverDynamic       UMETA(DisplayName = "Hover Dynamic", ToolTip = "Hovers in the air. Is still if not external forces are applied. Works without simulating physics, but rather by custom movement rules.")
};

UCLASS()
class ARTEFACTJUGGLE_API AArtefactBase : public AActor
{
	GENERATED_BODY()

public:
	AArtefactBase();

protected:
	virtual void BeginPlay() override;

	// Automatically called on clients when CurrentPosition replicates, and manually called on the server.
	UFUNCTION()
	void OnRep_CurrentPosition();

	// Central helper function that updates collision and movement replication based on CurrentPosition.
	void UpdateStateConfiguration();

	// Locks or unlocks X and Y rotation on the physics body so the artefact cannot tip over.
	void SetXYRotationLocked(bool bLocked);

	// Cached half-thickness of the artefact along its local Y-axis (in cm).
	float HalfThickness = 0.0f;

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

	UFUNCTION(BlueprintPure, Category = "Artefact|Dimensions")
	float GetHalfThickness() const { return HalfThickness; }

protected:
	// Replicated state variable. Only modified via SetArtefactPosition on the server.
	UPROPERTY(ReplicatedUsing = OnRep_CurrentPosition, BlueprintReadOnly, Category = "Artefact|State")
	EArtefactPosition CurrentPosition;

public:
	// The physical mesh visible in the world
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Artefact|Components")
	UStaticMeshComponent* ArtefactMesh;

	// Multiplier applied to this artefacts gravity while this artefact is falling (< 1.0 = floatier, > 1.0 = falls faster)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float GravityMultiplier = 1.0f;

	// Player affecting variables:

	// Multiplier applied to the carrier's Max Walk Speed while holding this artefact (< 1.0 = slower, > 1.0 = faster)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float MovementSpeedMultiplier = 1.0f;

	// Multiplier applied to the carrier's Rotation Rate while holding this artefact and moving on the ground (< 1.0 = slower turn, > 1.0 = faster turn)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.05", ClampMax = "3.0"))
	float RotationRateMultiplier = 1.0f;

	// Multiplier applied to the carrier's Gravity Scale while holding this artefact (< 1.0 = floatier, > 1.0 = falls faster)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float PlayerGravityMultiplier = 1.0f;

	// Multiplier applied to the carrier's Rotation Rate while in mid-air (0.0 = no turning, 720 = fastest possible turn)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.0", ClampMax = "720.0"))
	float JumpRotationRateMultiplier = 0.0f;

	// The number to replace the carrier's Air Control value while holding this artefact (0.01 minimum, 1.0 maximum)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Stats", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float AirControlMultiplier = 0.01f;

	// Put down physics attributes:

	// Defines how this artefact behaves when dropped or resting in the world.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Physics")
	EArtefactPhysicsBehaviour PhysicsBehaviour = EArtefactPhysicsBehaviour::StandSteady;

	// If true, the artefact is dropped right where it is currently held (keeping its location and rotation) instead of moving to DropOffset.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Placement")
	bool bDropInPlace = false;

	// Local offset relative to the character used when dropping the artefact (ignored if bDropInPlace is true).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Placement", meta = (EditCondition = "!bDropInPlace"))
	FVector DropOffset = FVector(64.0f, 0.0f, 0.0f);

	// If true, the artefact can be dropped above the player's head (is not recommended when using Physics Behaviour StandSteady or SimulatePhysics).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Placement", meta = (EditCondition = "bDropInPlace"))
	bool bDropAbovePlayer = true;

	// If true, the artefact can be dropped below the player (is not recommended when artefacts are thinner than 30 cm).
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Artefact|Placement", meta = (EditCondition = "bDropInPlace"))
	bool bDropBelowPlayer = true;

};