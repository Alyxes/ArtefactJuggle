// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "ArtefactJuggleCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/**
 *  A simple player-controllable third person character
 *  Implements a controllable orbiting camera
 */
UCLASS(abstract)
class AArtefactJuggleCharacter : public ACharacter
{
	GENERATED_BODY()

	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USpringArmComponent* CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FollowCamera;
	
protected:

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MouseLookAction;

	bool bIsPressingMove = false;

public:

	/** Constructor */
	AArtefactJuggleCharacter();

protected:

	// Runs after Blueprint component defaults are loaded, but before BeginPlay and movement updates
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

	// Automatically called on both client and server whenever movement mode changes (e.g., Walking <-> Falling)
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	/** Initialize input action bindings */
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

protected:

	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

	void FinishedJuggleMove();

	UFUNCTION()
	void OnRep_CurrentArtefact();

public:

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles look inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(float Yaw, float Pitch);

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

	UFUNCTION(BlueprintCallable, Server, Reliable, Category = "Artefact Juggle")
	void PickUpArtefact(AArtefactBase* ArtefactToPickUp);

	UFUNCTION(BlueprintCallable, Category = "Artefact Juggle")
	void DropArtefact();

	UFUNCTION(BlueprintCallable, Category = "Artefact Juggle")
	void StartArtefactJuggle();

	UFUNCTION(BlueprintCallable, Category = "Artefact Juggle")
	void StopArtefactJuggle();

	// Recalculates MaxWalkSpeed and RotationRate based on movement mode and currently held artefact
	UFUNCTION(BlueprintCallable, Category = "Artefact Juggle")
	void UpdateMovementStats();

	// Server RPC to synchronize modifier state from client to server
	UFUNCTION(Server, Reliable)
	void Server_SetModifierPressed(bool bNewPressed);

public:
	// Keeps track of the artefact the player is currently holding.
	UPROPERTY(ReplicatedUsing = OnRep_CurrentArtefact, BlueprintReadWrite, Category = "Artefact Juggle")
	AArtefactBase* CurrentArtefact;

	// Keeps track of if the player is holding an artefact.
	UPROPERTY(Replicated, BlueprintReadWrite, Category = "Artefact Juggle")
	bool bIsHoldingArtefact = false;

	// Keeps track of if the player is pushing the modifier-button.
	UPROPERTY(Replicated, BlueprintReadWrite, Category = "Artefact Juggle")
	bool bIsModifierPressed = false;

public:

	/** Returns CameraBoom subobject **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/** Returns FollowCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }

private:

	FRotator DefaultRotationRate;
	FRotator DefaultJumpRotationRate;
	float DefaultGravityMultiplier;
	float DefaultWalkSpeed;
	float DefaultAirControl;
};