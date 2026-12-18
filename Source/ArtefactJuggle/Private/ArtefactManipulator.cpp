#include "ArtefactManipulator.h"
#include "ArtefactBase.h"
#include "ArtefactJuggleCharacter.h"
#include "GameFramework/Character.h"
#include "Kismet/KismetMathLibrary.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/CharacterMovementComponent.h"

UArtefactManipulator::UArtefactManipulator()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Run AFTER character movement and skeletal mesh animations have updated for the frame
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	SetIsReplicatedByDefault(true);

	CurrentPosition = EArtefactPosition::Forward;
	PreviousPosition = EArtefactPosition::Forward;
	DropSnapProgressThreshold = 0.5f;

	InterpSpeed = 10.0f;
	bIsControllingArtefact = false;
	bIsGonnaPutDownArtefact = false;
	bHasNeutralizedInput = true;
	EquippedArtefact = nullptr;

	PreviousCharacterYaw = 0.0f;
	CurrentCharacterYawVelocityRad = 0.0f;

	CurrentLocalOffset = FVector::ZeroVector;
	CurrentLocalRotation = FRotator::ZeroRotator;
}

void UArtefactManipulator::CacheSlotComponents()
{
	SlotComponents.Empty();

	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || !OwnerCharacter->GetMesh()) return;

	TArray<USceneComponent*> FoundChildren;
	OwnerCharacter->GetMesh()->GetChildrenComponents(true, FoundChildren);

	for (USceneComponent* Comp : FoundChildren)
	{
		if (!Comp) continue;

		FString CompName = Comp->GetName();
		if (CompName.StartsWith("SlotForward"))
		{
			SlotComponents.Add(EArtefactPosition::Forward, Comp);
		}
		else if (CompName.StartsWith("SlotLeft"))
		{
			SlotComponents.Add(EArtefactPosition::Left, Comp);
		}
		else if (CompName.StartsWith("SlotRight"))
		{
			SlotComponents.Add(EArtefactPosition::Right, Comp);
		}
		else if (CompName.StartsWith("SlotUp"))
		{
			SlotComponents.Add(EArtefactPosition::Up, Comp);
		}
		else if (CompName.StartsWith("SlotDown"))
		{
			SlotComponents.Add(EArtefactPosition::Down, Comp);
		}
	}
}

FTransform UArtefactManipulator::GetTargetSlotTransform(EArtefactPosition Position) const
{
	// Look up the cached component directly in O(1) time.
	if (USceneComponent* const* FoundSlot = SlotComponents.Find(Position))
	{
		if (*FoundSlot)
		{
			FTransform SlotTransform = (*FoundSlot)->GetComponentTransform();

			if (EquippedArtefact && GetOwner())
			{
				// Calculate outward direction from character center to the slot.
				const FVector OwnerCenter = GetOwner()->GetActorLocation();
				const FVector OutwardDir = (SlotTransform.GetLocation() - OwnerCenter).GetSafeNormal();

				// Push the target location outward by the artefact's half-thickness.
				const FVector OffsetLocation = SlotTransform.GetLocation() + (OutwardDir * EquippedArtefact->GetHalfThickness());
				SlotTransform.SetLocation(OffsetLocation);
			}

			return SlotTransform;
		}
	}

	return FTransform::Identity;
}
void UArtefactManipulator::BeginPlay()
{
	Super::BeginPlay();

	CacheSlotComponents();
}

void UArtefactManipulator::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bIsGonnaPutDownArtefact) return;

	if (EquippedArtefact != nullptr && EquippedArtefact->GetRootComponent())
	{
		ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
		if (!OwnerCharacter || !OwnerCharacter->GetMesh()) return;

		// Calculate character's angular velocity around the Z-axis (in radians/sec) for centrifugal throw physics.
		float CurrentYaw = OwnerCharacter->GetActorRotation().Yaw;
		if (DeltaTime > SMALL_NUMBER)
		{
			float DeltaYawDeg = FMath::FindDeltaAngleDegrees(PreviousCharacterYaw, CurrentYaw);
			CurrentCharacterYawVelocityRad = FMath::DegreesToRadians(DeltaYawDeg / DeltaTime);
		}
		PreviousCharacterYaw = CurrentYaw;

		USceneComponent* ArtefactRoot = EquippedArtefact->GetRootComponent();
		FTransform MeshWorldTransform = OwnerCharacter->GetMesh()->GetComponentTransform();

		// 1. Get target slot transform in World Space, then convert to Character Mesh's Local Space
		FTransform TargetWorldTransform = GetTargetSlotTransform(CurrentPosition);
		FTransform TargetLocalTransform = TargetWorldTransform.GetRelativeTransform(MeshWorldTransform);

		// 2. Interpolate ONLY the local slot transition (zero lag when character walks or jumps)
		CurrentLocalOffset = FMath::VInterpTo(CurrentLocalOffset, TargetLocalTransform.GetLocation(), DeltaTime, InterpSpeed);
		CurrentLocalRotation = FMath::RInterpTo(CurrentLocalRotation, TargetLocalTransform.GetRotation().Rotator(), DeltaTime, InterpSpeed);

		// 3. Convert back to World Space and apply directly to the artefact
		FTransform FinalLocalTransform(CurrentLocalRotation, CurrentLocalOffset);
		FTransform FinalWorldTransform = FinalLocalTransform * MeshWorldTransform;

		ArtefactRoot->SetWorldLocationAndRotation(FinalWorldTransform.GetLocation(), FinalWorldTransform.GetRotation().Rotator());
	}
}

void UArtefactManipulator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UArtefactManipulator, EquippedArtefact);
	DOREPLIFETIME(UArtefactManipulator, CurrentPosition);
}

void UArtefactManipulator::SetIsControllingArtefact(bool bNewState)
{
	bIsControllingArtefact = bNewState;
}

void UArtefactManipulator::NotifyCharacterLanded()
{
	bCanMoveArtefactDown = true;
}

bool UArtefactManipulator::IsStandingOnHeldArtefact() const
{
	return (EquippedArtefact != nullptr && CurrentPosition == EArtefactPosition::Down);
}

void UArtefactManipulator::HandleDirectionInput(FVector2D InputVector, FVector CameraForwardVector)
{
	// SAFETY CHECK 1: Ensure we are in control mode and have a valid character
	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!bIsControllingArtefact || !OwnerCharacter) return;

	// FIX: Clear and robust deadzone check on the raw input vector length.
	// If the player releases the keys/stick, unlock the input system immediately and abort.
	if (InputVector.SizeSquared() < (0.5f * 0.5f))
	{
		bHasNeutralizedInput = true;
		return;
	}

	// SAFETY CHECK 2: Prevent input spamming if the player hasn't returned to neutral yet
	if (!bHasNeutralizedInput) return;

	// Lock input immediately for exactly ONE clean grid step
	bHasNeutralizedInput = false;

	EArtefactPosition NewTargetPosition = CurrentPosition;

	// 1. IS THE INPUT DOMINANTLY VERTICAL OR HORIZONTAL ON SCREEN?
	if (FMath::Abs(InputVector.Y) > FMath::Abs(InputVector.X))
	{
		// --- VERTICAL SCREEN MOVEMENT (W / S or Stick Up/Down) ---
		// W (InputVector.Y > 0) means "Move UP on screen". S means "Move DOWN on screen".
		bool bPressUpOnScreen = (InputVector.Y > 0.0f);

		if (bPressUpOnScreen)
		{
			switch (CurrentPosition)
			{
			case EArtefactPosition::Down:
				NewTargetPosition = EArtefactPosition::Forward;
				break;

			case EArtefactPosition::Forward:
				NewTargetPosition = EArtefactPosition::Up;
				break;

			default:
				NewTargetPosition = EArtefactPosition::Up;
				break;
			}
		}
		else // Pressing Down (S)
		{
			switch (CurrentPosition)
			{
			case EArtefactPosition::Up:
				NewTargetPosition = EArtefactPosition::Forward;
				break;

			case EArtefactPosition::Forward:
				NewTargetPosition = EArtefactPosition::Down;
				break;

			default:
				NewTargetPosition = EArtefactPosition::Down;
				break;
			}
		}
	}
	else
	{
		// --- HORIZONTAL SCREEN MOVEMENT (D / A or Stick Right/Left) ---
		// D (InputVector.X > 0) means "Move RIGHT on screen". A means "Move LEFT on screen".
		bool bPressRightOnScreen = (InputVector.X > 0.0f);

		// Get the clean, horizontal control rotation from the controller (ignoring pitch/camera tilt)
		FVector CamRight = FVector::ZeroVector;
		if (AController* CharacterController = OwnerCharacter->GetController())
		{
			const FRotator ControlRotation = CharacterController->GetControlRotation();
			const FRotator YawRotation(0.0f, ControlRotation.Yaw, 0.0f);

			// Get a perfect, flat world right vector from the view matrix
			CamRight = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
		}
		else
		{
			// Fallback if controller is missing
			CamRight = OwnerCharacter->GetActorRightVector();
		}

		// Get the character's physical right vector
		FVector CharRight = OwnerCharacter->GetActorRightVector();

		// Check if the camera's screen-right aligns with the character's physical right side
		float CameraSideDot = FVector::DotProduct(CamRight, CharRight);
		bool bCharRightIsScreenRight = (CameraSideDot > 0.0f);

		if (bPressRightOnScreen)
		{
			if (bCharRightIsScreenRight)
			{
				// Looking from behind: Screen Right = Character Right
				switch (CurrentPosition)
				{
				case EArtefactPosition::Left:
					NewTargetPosition = EArtefactPosition::Forward;
					break;

				case EArtefactPosition::Forward:
					NewTargetPosition = EArtefactPosition::Right;
					break;

				default:
					NewTargetPosition = EArtefactPosition::Right;
					break;
				}
			}
			else
			{
				// Looking from front: Screen Right = Character Left
				switch (CurrentPosition)
				{
				case EArtefactPosition::Right:
					NewTargetPosition = EArtefactPosition::Forward;
					break;

				case EArtefactPosition::Forward:
					NewTargetPosition = EArtefactPosition::Left;
					break;

				default:
					NewTargetPosition = EArtefactPosition::Left;
					break;
				}
			}
		}
		else // Pressing Left (A)
		{
			if (bCharRightIsScreenRight)
			{
				// Looking from behind: Screen Left = Character Left
				switch (CurrentPosition)
				{
				case EArtefactPosition::Right:
					NewTargetPosition = EArtefactPosition::Forward;
					break;

				case EArtefactPosition::Forward:
					NewTargetPosition = EArtefactPosition::Left;
					break;

				default:
					NewTargetPosition = EArtefactPosition::Left;
					break;
				}
			}
			else
			{
				// Looking from front: Screen Left = Character Right
				switch (CurrentPosition)
				{
				case EArtefactPosition::Left:
					NewTargetPosition = EArtefactPosition::Forward;
					break;

				case EArtefactPosition::Forward:
					NewTargetPosition = EArtefactPosition::Right;
					break;

				default:
					NewTargetPosition = EArtefactPosition::Right;
					break;
				}
			}
		}
	}

	// Prevent moving to Down again if we haven't landed from the previous Down-jump yet.
	if (NewTargetPosition == EArtefactPosition::Down && !bCanMoveArtefactDown) return;

	// NETWORK OPTIMIZATION: Only send RPC to server if the position actually changed.
	if (NewTargetPosition != CurrentPosition)
	{
		if (NewTargetPosition == EArtefactPosition::Down)
		{
			if (ACharacter* CharOwner = Cast<ACharacter>(GetOwner()))
			{
				if (CharOwner->GetCharacterMovement() && CharOwner->GetCharacterMovement()->IsMovingOnGround())
				{
					bCanMoveArtefactDown = false;
				}
			}
		}

		PreviousPosition = CurrentPosition;
		CurrentPosition = NewTargetPosition;

		// Update locally for instant visual responsiveness, then notify the server.
		Server_ChangePosition(NewTargetPosition);
	}
}

void UArtefactManipulator::SnapVisualOffsetToSlot(EArtefactPosition TargetSlot)
{
	if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
	{
		if (OwnerCharacter->GetMesh())
		{
			FTransform MeshWorldTransform = OwnerCharacter->GetMesh()->GetComponentTransform();
			FTransform SlotWorldTransform = GetTargetSlotTransform(TargetSlot);
			FTransform SlotLocalTransform = SlotWorldTransform.GetRelativeTransform(MeshWorldTransform);

			CurrentLocalOffset = SlotLocalTransform.GetLocation();
			CurrentLocalRotation = SlotLocalTransform.GetRotation().Rotator();
		}
	}
}

void UArtefactManipulator::OnRep_EquippedArtefact()
{
	// Whenever a client receives a newly equipped artefact over the network,
	// snap the local offset immediately to SlotForward so spectators never see a 1-frame snap from an old position.
	if (EquippedArtefact != nullptr)
	{
		SnapVisualOffsetToSlot(CurrentPosition);
	}
}

void UArtefactManipulator::Server_ChangePosition_Implementation(EArtefactPosition NewPosition)
{
	if (NewPosition == EArtefactPosition::Down && !bCanMoveArtefactDown)
	{
		return;
	}

	if (CurrentPosition != NewPosition)
	{
		PreviousPosition = CurrentPosition;
		CurrentPosition = NewPosition;

		// Trigger skateboard-style hop if moved to Down while standing on the ground
		if (NewPosition == EArtefactPosition::Down && EquippedArtefact)
		{
			if (AArtefactJuggleCharacter* CharOwner = Cast<AArtefactJuggleCharacter>(GetOwner()))
			{
				if (UCharacterMovementComponent* MoveComp = CharOwner->GetCharacterMovement())
				{
					if (MoveComp->IsMovingOnGround())
					{
						bCanMoveArtefactDown = false;

						// Brake horizontal movement immediately
						MoveComp->StopMovementImmediately();

						// Calculate exact upward velocity to clear the stone's full thickness + 15 cm margin
						const float StoneThickness = EquippedArtefact->GetHalfThickness() * 2.0f;
						const float TargetHopHeight = StoneThickness + 15.0f;
						const float EffectiveGravity = FMath::Abs(GetWorld()->GetGravityZ()) * MoveComp->GravityScale;
						const float RequiredJumpZ = FMath::Sqrt(2.0f * EffectiveGravity * TargetHopHeight);

						CharOwner->LaunchCharacter(FVector(0.0f, 0.0f, RequiredJumpZ), true, true);
					}
				}
			}
		}
	}

	if (EquippedArtefact)
	{
		EquippedArtefact->SetArtefactPosition(NewPosition);
	}
}

void UArtefactManipulator::Server_DropArtefact_Implementation(AArtefactBase* ArtefactToDrop, FVector FinalLocation, FRotator FinalRotation)
{
	if (ArtefactToDrop == nullptr) return;

	AArtefactJuggleCharacter* CharOwner = Cast<AArtefactJuggleCharacter>(GetOwner());
	if (!CharOwner) return;

	// 1. Stop manipulator interpolation immediately
	EquippedArtefact = nullptr;
	bIsControllingArtefact = false;

	CharOwner->StopArtefactJuggle();
	CharOwner->CurrentArtefact = nullptr;
	CharOwner->bIsHoldingArtefact = false;
	CharOwner->UpdateMovementStats();

	// 2. Teleport the artefact to the drop location WHILE collisions are still ignored (prevents pushing the player up)
	ArtefactToDrop->SetActorLocationAndRotation(FinalLocation, FinalRotation, false, nullptr, ETeleportType::TeleportPhysics);

	// 3. Activate ground state (collisions + server physics) AFTER it is safely in place
	ArtefactToDrop->SetArtefactPosition(EArtefactPosition::None);

	if (UPrimitiveComponent* ArtefactRoot = Cast<UPrimitiveComponent>(ArtefactToDrop->GetRootComponent()))
	{
		// Apply inherited movement and centrifugal velocity when released in SimulatePhysics mode.
		if (ArtefactToDrop->PhysicsBehaviour == EArtefactPhysicsBehaviour::SimulatePhysics)
		{
			// 1. Character's linear velocity (running/jumping)
			FVector LinearVelocity = CharOwner->GetVelocity();

			// 2. Tangential (centrifugal) velocity from character spinning: v = omega x r
			FVector AngularVelocityVec(0.0f, 0.0f, CurrentCharacterYawVelocityRad);
			FVector RadiusVector = FinalLocation - CharOwner->GetActorLocation();
			RadiusVector.Z = 0.0f; // Keep centrifugal throw horizontal

			FVector TangentialVelocity = FVector::CrossProduct(AngularVelocityVec, RadiusVector);

			// Combine linear and tangential velocity and apply to the physics body
			FVector TotalReleaseVelocity = LinearVelocity + TangentialVelocity;
			ArtefactRoot->SetPhysicsLinearVelocity(TotalReleaseVelocity);
			ArtefactRoot->SetPhysicsAngularVelocityInRadians(AngularVelocityVec);
		}

		ArtefactRoot->WakeAllRigidBodies();
	}

	// 4. Tell all clients to snap immediately and clear their manipulator reference
	ArtefactToDrop->Multicast_OnDropped(CharOwner, FinalLocation, FinalRotation);

	ResetCurrentPosition();

	// 5. Clear network ownership
	ArtefactToDrop->SetOwner(nullptr);
}
void UArtefactManipulator::ResetCurrentPosition()
{
	CurrentPosition = EArtefactPosition::Forward;
	PreviousPosition = EArtefactPosition::Forward;
	bIsGonnaPutDownArtefact = false;
	bHasNeutralizedInput = true;
	bCanMoveArtefactDown = true;

	// Snap local offset directly to SlotForward so it doesn't fly across the room on initial pickup.
	SnapVisualOffsetToSlot(EArtefactPosition::Forward);

	if (EquippedArtefact != nullptr)
	{
		EquippedArtefact->SetArtefactPosition(EArtefactPosition::Forward);
	}
}

void UArtefactManipulator::GetResolvedDropTransform(FVector& OutLocation, FRotator& OutRotation) const
{
	EArtefactPosition EffectivePosition = CurrentPosition;
	bool bSkipTransform = false;

	// 1. If the target slot itself is disallowed, redirect to Forward and skip snapping back.
	if (EquippedArtefact &&
		(!EquippedArtefact->bDropAbovePlayer && EffectivePosition == EArtefactPosition::Up
		|| !EquippedArtefact->bDropBelowPlayer && EffectivePosition == EArtefactPosition::Down))
	{
		EffectivePosition = EArtefactPosition::Forward;
		bSkipTransform = true;
	}

	// 2. If we are transitioning away from a disallowed previous slot, never snap back to it.
	if (EquippedArtefact &&
		((!EquippedArtefact->bDropAbovePlayer && PreviousPosition == EArtefactPosition::Up) ||
			(!EquippedArtefact->bDropBelowPlayer && PreviousPosition == EArtefactPosition::Down)))
	{
		bSkipTransform = true;
	}

	FTransform TargetTransform = GetTargetSlotTransform(EffectivePosition);
	FTransform ChosenTransform = TargetTransform;

	if (!bSkipTransform && EquippedArtefact && PreviousPosition != EffectivePosition)
	{
		FTransform PrevTransform = GetTargetSlotTransform(PreviousPosition);
		FVector PrevLoc = PrevTransform.GetLocation();
		FVector TargetLoc = TargetTransform.GetLocation();
		FVector CurrentLoc = EquippedArtefact->GetActorLocation();

		float TotalDist = FVector::Dist(PrevLoc, TargetLoc);
		if (TotalDist > 1.0f)
		{
			float CurrentDist = FVector::Dist(PrevLoc, CurrentLoc);
			float Progress = FMath::Clamp(CurrentDist / TotalDist, 0.0f, 1.0f);

			if (Progress < DropSnapProgressThreshold)
			{
				ChosenTransform = PrevTransform;
			}
		}
	}

	OutLocation = ChosenTransform.GetLocation();

	// Use the exact target rotation of the chosen slot (including Pitch and Roll)
	OutRotation = ChosenTransform.GetRotation().Rotator();
}