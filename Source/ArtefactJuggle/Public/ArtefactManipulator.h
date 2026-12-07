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

	UPROPERTY(ReplicatedUsing = OnRep_EquippedArtefact, BlueprintReadWrite, Category = "Artefact")
	class AArtefactBase* EquippedArtefact;

	// UPROPERTY(Replicated, BlueprintReadWrite, Category = "Artefact")
	bool bHasNeutralizedInput;

	UPROPERTY(BlueprintReadWrite, Category = "Artefact")
	bool bIsControllingArtefact;

	UPROPERTY(BlueprintReadWrite, Category = "Artefact")
	bool bIsGonnaPutDownArtefact;

protected:
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Artefact")
	EArtefactPosition CurrentPosition;

	UPROPERTY(EditAnywhere, Category = "Artefact Settings")
	float InterpSpeed;

	// Cached pointers to the slot SceneComponents on the character mesh for O(1) lookup in Tick
	UPROPERTY()
	TMap<EArtefactPosition, USceneComponent*> SlotComponents;

	// Local offset and rotation relative to the character's mesh (eliminates movement lag)
	FVector CurrentLocalOffset;
	FRotator CurrentLocalRotation;

	FTransform GetTargetSlotTransform(EArtefactPosition Position) const;
};