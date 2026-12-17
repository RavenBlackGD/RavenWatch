// Fill out your copyright notice in the Description page of Project Settings.

#include "YardGate.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"

AYardGate::AYardGate()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    OpeningWidth = 840.0f;
    LeafInset = 60.0f;
    LeafParkGap = 60.0f;
    BarrierInset = 300.0f;
    BarrierSideGap = 90.0f;
    BarrierHinge = FVector(0.0f, 0.0f, 95.0f);
    BarrierLiftAngle = 80.0f;
    InteractHeight = 250.0f;
    MoveTime = 4.0f;
    OpenPrompt = NSLOCTEXT("YardGate", "Open", "Open Gate");
    ClosePrompt = NSLOCTEXT("YardGate", "Close", "Close Gate");
    bStartOpen = false;
    MoveSound = nullptr;
    bTargetOpen = false;
    Progress = 0.0f;

    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);

    // Each part blocks with its own mesh collision, so the shut gate stops the player and the interact trace finds it
    auto MakePart = [this](const TCHAR* Name, USceneComponent* Parent)
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(Parent);
        Part->SetMobility(EComponentMobility::Movable);
        return Part;
    };
    LeafLeft = MakePart(TEXT("LeafLeft"), Root);
    LeafRight = MakePart(TEXT("LeafRight"), Root);
    BarrierBaseLeft = MakePart(TEXT("BarrierBaseLeft"), Root);
    BarrierBaseRight = MakePart(TEXT("BarrierBaseRight"), Root);
    BarrierArmLeft = MakePart(TEXT("BarrierArmLeft"), BarrierBaseLeft);
    BarrierArmRight = MakePart(TEXT("BarrierArmRight"), BarrierBaseRight);

    InteractZone = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractZone"));
    InteractZone->SetupAttachment(Root);
    InteractZone->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    InteractZone->SetCollisionResponseToAllChannels(ECR_Ignore);
    InteractZone->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    InteractZone->SetCanEverAffectNavigation(false);
}

void AYardGate::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    // Shows it in the editor the way the level will start
    bTargetOpen = bStartOpen;
    Progress = bStartOpen ? 1.0f : 0.0f;
    PlaceParts(Progress);
    FitInteractZone();
}

void AYardGate::BeginPlay()
{
    Super::BeginPlay();
    bTargetOpen = bStartOpen;
    Progress = bStartOpen ? 1.0f : 0.0f;
    PlaceParts(Progress);
    FitInteractZone();
    InteractionData.InteractionName = bTargetOpen ? ClosePrompt : OpenPrompt;
    InteractionData.InteractionDuration = 0.0f;
}

void AYardGate::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    // Runs toward whichever way it was last sent and stops there
    const float Target = bTargetOpen ? 1.0f : 0.0f;
    Progress = FMath::FInterpConstantTo(Progress, Target, DeltaTime, 1.0f / MoveTime);
    PlaceParts(Progress);
    if (FMath::IsNearlyEqual(Progress, Target))
    {
        SetActorTickEnabled(false);
    }
}

void AYardGate::PlaceParts(float Alpha)
{
    const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
    const float Half = OpeningWidth * 0.5f;

    // Each leaf covers half the opening when shut, stretched to fit whatever width it was made at
    const UStaticMesh* LeafMesh = LeafLeft->GetStaticMesh();
    const float LeafWidth = LeafMesh ? LeafMesh->GetBounds().BoxExtent.Y * 2.0f : 0.0f;
    const FVector LeafScale(1.0f, LeafWidth > 0.0f ? Half / LeafWidth : 1.0f, 1.0f);
    const float LeafY = FMath::Lerp(Half * 0.5f, Half * 1.5f + LeafParkGap, Eased);
    LeafLeft->SetRelativeLocation(FVector(-LeafInset, -LeafY, 0.0f));
    LeafRight->SetRelativeLocation(FVector(-LeafInset, LeafY, 0.0f));
    LeafLeft->SetRelativeScale3D(LeafScale);
    LeafRight->SetRelativeScale3D(LeafScale);

    // The arm mesh points one way along Y; each housing turns so its arm reaches across the opening
    const UStaticMesh* ArmMesh = BarrierArmLeft->GetStaticMesh();
    const float ArmSide = (ArmMesh && ArmMesh->GetBounds().Origin.Y < 0.0f) ? -1.0f : 1.0f;
    const float BarrierY = Half + BarrierSideGap;
    BarrierBaseLeft->SetRelativeLocationAndRotation(FVector(-BarrierInset, -BarrierY, 0.0f), FRotator(0.0f, ArmSide > 0.0f ? 0.0f : 180.0f, 0.0f));
    BarrierBaseRight->SetRelativeLocationAndRotation(FVector(-BarrierInset, BarrierY, 0.0f), FRotator(0.0f, ArmSide > 0.0f ? 180.0f : 0.0f, 0.0f));

    // Turns about the hinge whichever way takes the tip up
    float Lift = FMath::DegreesToRadians(BarrierLiftAngle * Eased);
    if (FQuat(FVector::ForwardVector, Lift).RotateVector(FVector(0.0f, ArmSide, 0.0f)).Z < 0.0f)
    {
        Lift = -Lift;
    }
    const FRotator ArmRotation = FQuat(FVector::ForwardVector, Lift).Rotator();
    BarrierArmLeft->SetRelativeLocationAndRotation(BarrierHinge, ArmRotation);
    BarrierArmRight->SetRelativeLocationAndRotation(BarrierHinge, ArmRotation);
}

void AYardGate::FitInteractZone()
{
    // Spans the opening from the fence line back to the barriers
    const float Half = OpeningWidth * 0.5f;
    InteractZone->SetRelativeLocation(FVector(-BarrierInset * 0.5f, 0.0f, InteractHeight * 0.5f));
    InteractZone->SetBoxExtent(FVector(BarrierInset * 0.5f, Half, InteractHeight * 0.5f));
}

void AYardGate::BeginFocus()
{
    TArray<UStaticMeshComponent*> Parts;
    GetComponents(Parts);
    for (UStaticMeshComponent* Part : Parts)
    {
        Part->SetRenderCustomDepth(true);
    }
}

void AYardGate::EndFocus()
{
    TArray<UStaticMeshComponent*> Parts;
    GetComponents(Parts);
    for (UStaticMeshComponent* Part : Parts)
    {
        Part->SetRenderCustomDepth(false);
    }
}

void AYardGate::BeginInteract()
{
}

void AYardGate::EndInteract()
{
}

void AYardGate::Interact()
{
    bTargetOpen = !bTargetOpen;
    InteractionData.InteractionName = bTargetOpen ? ClosePrompt : OpenPrompt;

    if (MoveSound)
    {
        UGameplayStatics::PlaySoundAtLocation(this, MoveSound, GetActorLocation());
    }
    SetActorTickEnabled(true);
}
