// Copyright Epic Games, Inc. All Rights Reserved.

#include "ArtefactJuggleCharacter.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "ArtefactJuggle.h"
#include "ArtefactManipulator.h"
#include "ArtefactBase.h"
#include "Net/UnrealNetwork.h"

AArtefactJuggleCharacter::AArtefactJuggleCharacter()
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
		
	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 720.0f, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f;
	CameraBoom->bUsePawnControlRotation = true;

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// Note: The skeletal mesh and anim blueprint references on the Mesh component (inherited from Character) 
	// are set in the derived blueprint asset named ThirdPersonCharacter (to avoid direct content references in C++)
	bIsModifierPressed = false;

	bReplicates = true;
	SetReplicateMovement(true);
}

void AArtefactJuggleCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// This macro tells Unreal Engine to replicate these properties from server -> clients whenever they change.
	DOREPLIFETIME(AArtefactJuggleCharacter, CurrentArtefact);
	DOREPLIFETIME(AArtefactJuggleCharacter, bIsHoldingArtefact);
	DOREPLIFETIME(AArtefactJuggleCharacter, bIsModifierPressed);
}

void AArtefactJuggleCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AArtefactJuggleCharacter::Move);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Completed, this, &AArtefactJuggleCharacter::FinishedJuggleMove);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AArtefactJuggleCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AArtefactJuggleCharacter::Look);
	}
	else
	{
		UE_LOG(LogArtefactJuggle, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void AArtefactJuggleCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Read the RotationRate set in the Character Blueprint before any falling/movement occurs
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		DefaultRotationRate = MoveComp->RotationRate;
		DefaultJumpRotationRate = FRotator::ZeroRotator;
		DefaultGravityMultiplier = MoveComp->GravityScale;
		DefaultWalkSpeed = MoveComp->MaxWalkSpeed;
		DefaultAirControl = MoveComp->AirControl;
	}
}
void AArtefactJuggleCharacter::BeginPlay()
{
	Super::BeginPlay();

}

void AArtefactJuggleCharacter::Move(const FInputActionValue& Value)
{
	bIsPressingMove = true;

	FVector2D MovementVector = Value.Get<FVector2D>();

	// If the player is actively controlling the artefact, freeze movement.
	if (bIsModifierPressed)
	{		
		UArtefactManipulator* Manipulator = FindComponentByClass<UArtefactManipulator>();

		if (Manipulator && FollowCamera)
		{
			// Get the camera's forward vector to determine screen space direction
			FVector CameraForward = FollowCamera->GetForwardVector();
			
			// Pass both the input vector AND the camera direction to the manipulator
			Manipulator->HandleDirectionInput(MovementVector, CameraForward);
		}
		return;
	}

	DoMove(MovementVector.X, MovementVector.Y);
}

void AArtefactJuggleCharacter::FinishedJuggleMove()
{
	bIsPressingMove = false;

	UArtefactManipulator* Manipulator = FindComponentByClass<UArtefactManipulator>();
	if (Manipulator)
	{
		Manipulator->bHasNeutralizedInput = true;
	}
}
void AArtefactJuggleCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void AArtefactJuggleCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void AArtefactJuggleCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AArtefactJuggleCharacter::DoJumpStart()
{
	// signal the character to jump
	Jump();
}

void AArtefactJuggleCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
}

void AArtefactJuggleCharacter::OnRep_CurrentArtefact()
{
	// Automatically runs on clients when CurrentArtefact replicates from the server
	UpdateMovementStats();
}

void AArtefactJuggleCharacter::Server_SetModifierPressed_Implementation(bool bNewPressed)
{
	bIsModifierPressed = bNewPressed;
}

void AArtefactJuggleCharacter::UpdateMovementStats()
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp) return;

	// 1. Calculate target walk speed
	// Defaults to DefaultNumbers if no artefact is held, otherwise uses the multiplier from the currently held artefact.
	MoveComp->MaxWalkSpeed = (CurrentArtefact != nullptr) ? DefaultWalkSpeed * CurrentArtefact->MovementSpeedMultiplier : DefaultWalkSpeed;
	MoveComp->GravityScale = (CurrentArtefact != nullptr) ? CurrentArtefact->PlayerGravityMultiplier : DefaultGravityMultiplier;
	MoveComp->AirControl = (CurrentArtefact != nullptr) ? CurrentArtefact->AirControlMultiplier : DefaultAirControl;

	// 2. Calculate target rotation rate (both on ground and in mid-air)
	if (MoveComp->MovementMode == MOVE_Falling)
	{
		float JumpRotMultiplier = (CurrentArtefact != nullptr) ? CurrentArtefact->JumpRotationRateMultiplier : 0.0f;
		if (JumpRotMultiplier <= 0.0f)
		{
			// If the artefact has a zero multiplier, we want to prevent any rotation while in mid-air.
			MoveComp->RotationRate = DefaultJumpRotationRate;
		}
		else
		{
			// Otherwise, apply the artefact's multiplier to the default jump rotation rate.
			MoveComp->RotationRate = FRotator(0.0f, JumpRotMultiplier, 0.0f);
		}
	}
	else
	{
		// Defaults to 1.0 if no artefact is held, otherwise uses the multiplier from the currently held artefact
		float RotMultiplier = (CurrentArtefact != nullptr) ? CurrentArtefact->RotationRateMultiplier : 1.0f;
		MoveComp->RotationRate = DefaultRotationRate * RotMultiplier;
	}
}

void AArtefactJuggleCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	// Re-apply movement stats so landing restores the artefact-adjusted rotation rate rather than hardcoding defaults
	UpdateMovementStats();
}

void AArtefactJuggleCharacter::PickUpArtefact_Implementation(AArtefactBase* ArtefactToPickUp)
{
	// Safety check: abort if invalid, already holding something, or already owned by another player
	if (ArtefactToPickUp == nullptr || bIsHoldingArtefact || ArtefactToPickUp->GetOwner() != nullptr)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Yellow, TEXT("C++: PickUp failed - Invalid or already holding."));
		}
		return;
	}

	UArtefactManipulator* Manipulator = FindComponentByClass<UArtefactManipulator>();
	if (Manipulator)
	{
		// 1. Assign artefact references
		Manipulator->EquippedArtefact = ArtefactToPickUp;
		CurrentArtefact = ArtefactToPickUp;
		UpdateMovementStats();

		// 3. Update holding states and network ownership
		bIsHoldingArtefact = true;
		ArtefactToPickUp->SetOwner(this);

		// 4. Set authoritative position state (automatically updates collision & movement replication on server & clients)
		ArtefactToPickUp->SetArtefactPosition(EArtefactPosition::Forward);
		Manipulator->ResetCurrentPosition();

		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Cyan, TEXT("C++: Artefact Attached to SlotForward successfully!"));
		}
	}
}

void AArtefactJuggleCharacter::DropArtefact()
{
	// 1. SAFETY CHECK: Abort if we are not holding an artefact or the reference is invalid
	if (!bIsHoldingArtefact || CurrentArtefact == nullptr)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("C++: No Artefact carried! Cannot drop!"));
		}
		return;
	}

	UArtefactManipulator* Manipulator = FindComponentByClass<UArtefactManipulator>();
	if (Manipulator)
	{
		Manipulator->bIsGonnaPutDownArtefact = true;
	}
	else
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Red, TEXT("C++: Manipulator component missing!"));
		return;
	}

	FCollisionQueryParams TraceParams;
	TraceParams.AddIgnoredActor(this);
	TraceParams.AddIgnoredActor(CurrentArtefact);

	FVector FinalDropLocation = FVector::ZeroVector;
	FRotator PutdownRotation = FRotator::ZeroRotator;

	// 2. DETERMINE TARGET LOCATION AND ROTATION
	if (CurrentArtefact->bDropInPlace)
	{
		// Keep the exact world location and rotation where the artefact is currently held
		FinalDropLocation = CurrentArtefact->GetActorLocation();
		PutdownRotation = CurrentArtefact->GetActorRotation();
	}
	else
	{
		// Convert the artefact's local DropOffset into world space relative to the character
		FVector CharacterCenter = GetActorLocation();
		FVector DesiredWorldLocation = GetActorTransform().TransformPosition(CurrentArtefact->DropOffset);

		// Horizontal raycast from character center to desired location to prevent placing inside walls
		FHitResult WallHit;
		FinalDropLocation = DesiredWorldLocation;

		if (GetWorld()->LineTraceSingleByChannel(WallHit, CharacterCenter, DesiredWorldLocation, ECC_Visibility, TraceParams))
		{
			FVector TraceDirection = (DesiredWorldLocation - CharacterCenter).GetSafeNormal();
			FinalDropLocation = WallHit.Location - (TraceDirection * 5.0f);
		}

		FRotator CharacterRotation = GetActorRotation();
		PutdownRotation = FRotator(0.0f, CharacterRotation.Yaw - 90.0f, 0.0f);
	}

	// 3. GROUND REQUIREMENT CHECK (Only for grounded physics behaviours)
	const bool bRequiresGround = (CurrentArtefact->PhysicsBehaviour == EArtefactPhysicsBehaviour::StandSteady ||
		CurrentArtefact->PhysicsBehaviour == EArtefactPhysicsBehaviour::SimulatePhysics);

	if (bRequiresGround)
	{
		float MaxDropDepth = 200.0f;
		FVector GroundTraceStart = FinalDropLocation;
		FVector GroundTraceEnd = GroundTraceStart - FVector(0.0f, 0.0f, MaxDropDepth);

		FHitResult GroundHit;
		if (!GetWorld()->LineTraceSingleByChannel(GroundHit, GroundTraceStart, GroundTraceEnd, ECC_Visibility, TraceParams))
		{
			// BLOCKED MECHANIC: No ground detected within 200 units. Abort the drop!
			Manipulator->bIsGonnaPutDownArtefact = false;
			if (GEngine)
			{
				GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Red, TEXT("C++: Cannot drop here - Ground too far down or abyss!"));
			}
			return;
		}
	}

	// 4. CLIENT-SIDE VISUAL PREDICTION
	if (!HasAuthority())
	{
		Manipulator->EquippedArtefact = nullptr;
		Manipulator->bIsControllingArtefact = false;
		CurrentArtefact->SetActorLocationAndRotation(FinalDropLocation, PutdownRotation, false, nullptr, ETeleportType::TeleportPhysics);
	}

	// 5. CALL SERVER FUNCTION TO EXECUTE THE DROP
	Manipulator->Server_DropArtefact(CurrentArtefact, FinalDropLocation, PutdownRotation);
}
//void AArtefactJuggleCharacter::DropArtefact()
//{
//	// 1. SAFETY CHECK: Abort if we are not holding an artefact or the reference is invalid
//	if (!bIsHoldingArtefact || CurrentArtefact == nullptr)
//	{
//		if (GEngine)
//		{
//			GEngine->AddOnScreenDebugMessage(-1, 5.f, FColor::Red, TEXT("C++: No Artefact carried! Cannot drop!"));
//		}
//		return;
//	}
//
//	UArtefactManipulator* Manipulator = FindComponentByClass<UArtefactManipulator>();
//	if (Manipulator)
//	{
//		Manipulator->bIsGonnaPutDownArtefact = true;
//	}
//	else
//	{
//		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Red, TEXT("C++: Manipulator component missing!"));
//		return;
//	}
//
//	// 2. PRE-COMPUTE GROUND TRACE CONDITIONS FIRST
//	// Start from the character's reliable center point (immune to being inside walls)
//	FVector CharacterCenter = GetActorLocation();
//	FVector ForwardDirection = GetActorForwardVector();
//
//	// Max distance we prefer to place the stone (64 units forward)
//	float TargetDistance = 64.0f;
//	FVector HorizontalTraceEnd = CharacterCenter + (ForwardDirection * TargetDistance);
//
//	FCollisionQueryParams TraceParams;
//	TraceParams.AddIgnoredActor(this);
//	TraceParams.AddIgnoredActor(CurrentArtefact);
//
//	// 3. HORIZONTAL RAYCAST: Check for walls or obstacles in front of the character center
//	FHitResult WallHit;
//	FVector FinalHorizontalLocation = HorizontalTraceEnd;
//
//	if (GetWorld()->LineTraceSingleByChannel(WallHit, CharacterCenter, HorizontalTraceEnd, ECC_Visibility, TraceParams))
//	{
//		// Obstacle found! Pull the placement point back to the wall surface, minus a small margin (e.g., 5 units)
//		FinalHorizontalLocation = WallHit.Location - (ForwardDirection * 5.0f);
//	}
//
//	// 4. VERTICAL RAYCAST: Detect the floor starting from our safe horizontal location
//	float MaxDropDepth = 200.0f; // Maximum distance allowed to drop into a pit or slope
//	FVector GroundTraceStart = FinalHorizontalLocation;
//	FVector GroundTraceEnd = GroundTraceStart - FVector(0.0f, 0.0f, MaxDropDepth);
//
//	FHitResult GroundHit;
//	if (!GetWorld()->LineTraceSingleByChannel(GroundHit, GroundTraceStart, GroundTraceEnd, ECC_Visibility, TraceParams))
//	{
//		// BLOCKED MECHANIC: No ground detected within 200 units. Abort the drop entirely!
//		Manipulator->bIsGonnaPutDownArtefact = false;
//		GEngine->AddOnScreenDebugMessage(-1, 2.f, FColor::Red, TEXT("C++: Cannot drop here - Ground too far down or abyss!"));
//		return;
//	}
//
//	FRotator CharacterRotation = GetActorRotation();
//	FRotator PutdownRotation = FRotator(0.0f, CharacterRotation.Yaw - 90.0f, 0.0f);
//	// CurrentArtefact->SetActorRotation(PutdownRotation);
//
//	// Calculate final world position sitting flat on the detected ground
//	FVector FinalDropLocation = FinalHorizontalLocation;
//
//	// Client-side visual prediction: immediately place the stone at the drop spot locally,
//	// so it snaps instantaneously without waiting for the server round-trip.
//	if (!HasAuthority())
//	{
//		Manipulator->EquippedArtefact = nullptr;
//		Manipulator->bIsControllingArtefact = false;
//		CurrentArtefact->SetActorLocationAndRotation(FinalDropLocation, PutdownRotation, false, nullptr, ETeleportType::TeleportPhysics);
//	}
//
//	// 5. CALL SERVER FUNCTION TO EXECUTE THE DROP: This ensures the server validates and replicates the drop to all clients
//	Manipulator->Server_DropArtefact(CurrentArtefact, FinalDropLocation, PutdownRotation);
//}

void AArtefactJuggleCharacter::StartArtefactJuggle()
{
	// Only activate control if there actually is an artefact.
	if (bIsHoldingArtefact && CurrentArtefact != nullptr)
	{
		// 1. Local prediction for instant input response.
		bIsModifierPressed = true;

		// 2. Notify server so it updates the authoritative state and replicates to other players.
		if (!HasAuthority())
		{
			Server_SetModifierPressed(true);
		}

		UArtefactManipulator* Manipulator = FindComponentByClass<UArtefactManipulator>();
		if (Manipulator)
		{
			// Tell the manipulator that we started to control the artefact.
			Manipulator->bIsControllingArtefact = true;

			if (bIsPressingMove)
				Manipulator->bHasNeutralizedInput = false;
			else
				Manipulator->bHasNeutralizedInput = true;
		}
	}
}
void AArtefactJuggleCharacter::StopArtefactJuggle()
{
	// 1. Local prediction
	bIsModifierPressed = false;

	// 2. Notify server
	if (!HasAuthority())
	{
		Server_SetModifierPressed(false);
	}

	UArtefactManipulator* Manipulator = FindComponentByClass<UArtefactManipulator>();
	if (Manipulator)
	{
		// Shutting off controlling mode.
		Manipulator->bIsControllingArtefact = false;
		Manipulator->bHasNeutralizedInput = true;
	}
}