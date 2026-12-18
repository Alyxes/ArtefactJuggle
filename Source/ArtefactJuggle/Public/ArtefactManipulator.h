#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ArtefactManipulator.generated.h"

// Framåtdeklaration av både klassen och enumen.
class AArtefactBase;
enum class EArtefactPosition : uint8;

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class ARTEFACTJUGGLE_API UArtefactManipulator : public UActorComponent
{
	GENERATED_BODY()

public:
	UArtefactManipulator();

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnRep_EquippedArtefact();

	void CacheSlotComponents();

	void SnapVisualOffsetToSlot(EArtefactPosition TargetSlot);

public:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void SetIsControllingArtefact(bool bNewState);

	void HandleDirectionInput(FVector2D InputVector, FVector CameraForwardVector);

	UFUNCTION(BlueprintCallable)
	void ResetCurrentPosition();

	UFUNCTION(Server, Reliable)
	void Server_ChangePosition(EArtefactPosition NewPosition);

	UFUNCTION(Server, Reliable)
	void Server_DropArtefact(class AArtefactBase* ArtefactToDrop, FVector FinalLocation, FRotator FinalRotation);

	// Calculates the exact target location and upright rotation based on the snap threshold when dropping in place.
	UFUNCTION(BlueprintCallable, Category = "Artefact")
	void GetResolvedDropTransform(FVector& OutLocation, FRotator& OutRotation) const;

	UPROPERTY(ReplicatedUsing = OnRep_EquippedArtefact, BlueprintReadWrite, Category = "Artefact")
	class AArtefactBase* EquippedArtefact;

	// Called by the character when landing so moving the artefact to Down is allowed again.
	void NotifyCharacterLanded();

	// Returns true if the character is currently standing on a held artefact in the Down slot.
	UFUNCTION(BlueprintPure, Category = "Artefact")
	bool IsStandingOnHeldArtefact() const;

	bool bHasNeutralizedInput;

	UPROPERTY(BlueprintReadWrite, Category = "Artefact")
	bool bIsControllingArtefact;

	UPROPERTY(BlueprintReadWrite, Category = "Artefact")
	bool bIsGonnaPutDownArtefact;

	// Threshold (0.0 - 1.0) for how far the artefact must have moved toward the new slot to snap forward instead of back.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Artefact Settings", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DropSnapProgressThreshold;

protected:
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Artefact")
	EArtefactPosition CurrentPosition;

	// Stores the previous slot to measure transition progress when dropping in .
	EArtefactPosition PreviousPosition;

	UPROPERTY(EditAnywhere, Category = "Artefact Settings")
	float InterpSpeed;

	// Cached pointers to the slot SceneComponents on the character mesh for O(1) lookup in Tick.
	UPROPERTY()
	TMap<EArtefactPosition, USceneComponent*> SlotComponents;

	// Local offset and rotation relative to the character's mesh (eliminates movement lag).
	FVector CurrentLocalOffset;
	FRotator CurrentLocalRotation;

	// Tracks the character's previous frame Yaw to calculate accurate angular velocity for centrifugal release.
	float PreviousCharacterYaw;
	float CurrentCharacterYawVelocityRad;

	// Prevents moving the artefact to Down again until the previous Down-jump has landed.
	bool bCanMoveArtefactDown = true;

	FTransform GetTargetSlotTransform(EArtefactPosition Position) const;
};