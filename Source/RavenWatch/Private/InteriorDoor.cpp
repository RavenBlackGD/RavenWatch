// Fill out your copyright notice in the Description page of Project Settings.

#include "InteriorDoor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

AInteriorDoor::AInteriorDoor()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    HingeOffset = FVector(0.0f, -60.0f, 0.0f);
    OpenAngle = 95.0f;
    MoveTime = 0.8f;
    AutoCloseDelay = 0.0f;
    InteractDepth = 60.0f;
    OpenPrompt = NSLOCTEXT("InteriorDoor", "Open", "Open Door");
    ClosePrompt = NSLOCTEXT("InteriorDoor", "Close", "Close Door");
    bStartOpen = false;
    OpenSound = nullptr;
    CloseSound = nullptr;
    bTargetOpen = false;
    Progress = 0.0f;
    SwingSign = 1.0f;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);

    // Blocks with its own mesh collision, so a shut door stops the player and the interact trace finds it
    Leaf = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Leaf"));
    Leaf->SetupAttachment(Root);
    Leaf->SetMobility(EComponentMobility::Movable);

    InteractZone = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractZone"));
    InteractZone->SetupAttachment(Root);
    InteractZone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    InteractZone->SetCollisionResponseToAllChannels(ECR_Ignore);
    InteractZone->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    InteractZone->SetCanEverAffectNavigation(false);
}

void AInteriorDoor::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    // Shows it in the editor the way the level will start
    bTargetOpen = bStartOpen;
    Progress = bStartOpen ? 1.0f : 0.0f;
    PlaceLeaf(Progress);
    FitInteractZone();
}

void AInteriorDoor::BeginPlay()
{
    Super::BeginPlay();
    bTargetOpen = bStartOpen;
    Progress = bStartOpen ? 1.0f : 0.0f;
    PlaceLeaf(Progress);
    FitInteractZone();
    InteractionData.InteractionName = bTargetOpen ? ClosePrompt : OpenPrompt;
    InteractionData.InteractionDuration = 0.0f;
}

void AInteriorDoor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(AutoCloseTimer);
    Super::EndPlay(EndPlayReason);
}

void AInteriorDoor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // Runs toward whichever way it was last sent and stops there
    const float Target = bTargetOpen ? 1.0f : 0.0f;
    Progress = FMath::FInterpConstantTo(Progress, Target, DeltaTime, 1.0f / MoveTime);
    PlaceLeaf(Progress);
    if (FMath::IsNearlyEqual(Progress, Target))
    {
        SetActorTickEnabled(false);
        if (bTargetOpen && AutoCloseDelay > 0.0f)
        {
            GetWorldTimerManager().SetTimer(AutoCloseTimer, this, &AInteriorDoor::AutoClose, AutoCloseDelay, false);
        }
    }
}

void AInteriorDoor::PlaceLeaf(float Alpha)
{
    const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);

    // A leaf reaching -Y turns the other way to swing the same side
    const UStaticMesh* LeafMesh = Leaf->GetStaticMesh();
    const float Reach = (LeafMesh && LeafMesh->GetBounds().Origin.Y < 0.0f) ? -1.0f : 1.0f;
    Leaf->SetRelativeLocationAndRotation(HingeOffset, FRotator(0.0f, SwingSign * Reach * OpenAngle * Eased, 0.0f));
}

void AInteriorDoor::FitInteractZone()
{
    // Spans the shut leaf, reaching out both sides of the doorway
    const UStaticMesh* LeafMesh = Leaf->GetStaticMesh();
    if (!LeafMesh)
    {
        return;
    }
    const FBox Shut = LeafMesh->GetBoundingBox().ShiftBy(HingeOffset);
    InteractZone->SetRelativeLocation(FVector(0.0f, Shut.GetCenter().Y, Shut.GetCenter().Z));
    InteractZone->SetBoxExtent(FVector(InteractDepth, Shut.GetExtent().Y, Shut.GetExtent().Z));
}

void AInteriorDoor::MoveTo(bool bOpen)
{
    GetWorldTimerManager().ClearTimer(AutoCloseTimer);
    bTargetOpen = bOpen;
    InteractionData.InteractionName = bTargetOpen ? ClosePrompt : OpenPrompt;

    if (USoundBase* Sound = bOpen ? OpenSound : CloseSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
    }
    SetActorTickEnabled(true);
}

void AInteriorDoor::AutoClose()
{
    MoveTo(false);
}

void AInteriorDoor::Interact()
{
    // A shut door picks its swing from the side the player stands on, so it always opens away from them
    if (!bTargetOpen && Progress <= KINDA_SMALL_NUMBER)
    {
        if (const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
        {
            const FVector Local = GetActorTransform().InverseTransformPosition(Player->GetActorLocation());
            SwingSign = Local.X >= 0.0f ? 1.0f : -1.0f;
        }
    }
    MoveTo(!bTargetOpen);
}

void AInteriorDoor::BeginFocus()
{
    Leaf->SetRenderCustomDepth(true);
}

void AInteriorDoor::EndFocus()
{
    Leaf->SetRenderCustomDepth(false);
}

void AInteriorDoor::BeginInteract()
{
}

void AInteriorDoor::EndInteract()
{
}
