// Fill out your copyright notice in the Description page of Project Settings.

#include "ChainGate.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"

AChainGate::AChainGate()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

    // Stops pawns only. Shots and aim traces pass through.
    Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
    Blocker->SetupAttachment(RootComponent);
    Blocker->SetCollisionObjectType(ECC_WorldDynamic);
    Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Blocker->SetCollisionResponseToAllChannels(ECR_Ignore);
    Blocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);

    // The navmesh ignores the gate, so opening it needs no rebuild. The next area has no enemies until its mission starts.
    Blocker->SetCanEverAffectNavigation(false);

    // Only for looks
    GateMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GateMesh"));
    GateMesh->SetupAttachment(RootComponent);
    GateMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GateMesh->SetCanEverAffectNavigation(false);

    // Notices pawns only, so shots fired through the next area's start cell aren't caught
    EntryTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("EntryTrigger"));
    EntryTrigger->SetupAttachment(RootComponent);
    EntryTrigger->SetCollisionObjectType(ECC_WorldDynamic);
    EntryTrigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    EntryTrigger->SetCollisionResponseToAllChannels(ECR_Ignore);
    EntryTrigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    EntryTrigger->SetCanEverAffectNavigation(false);
}

void AChainGate::BeginPlay()
{
    Super::BeginPlay();

    EntryTrigger->OnComponentBeginOverlap.AddDynamic(this, &AChainGate::OnEntryOverlap);
}

void AChainGate::FitToCell(float CellSize)
{
    const float Half = CellSize * 0.5f;

    // On the edge between the two cells, across all of it, standing on the floor
    Blocker->SetBoxExtent(FVector(BlockerThickness * 0.5f, Half, Height * 0.5f));
    Blocker->SetRelativeLocation(FVector(0.0f, 0.0f, Height * 0.5f));

    // All of the next area's start cell, which is ahead of the gate along +X
    EntryTrigger->SetBoxExtent(FVector(Half, Half, Height * 0.5f));
    EntryTrigger->SetRelativeLocation(FVector(Half, 0.0f, Height * 0.5f));

    // Stretch the look over the Blocker, wherever the mesh's pivot is
    const UStaticMesh* Mesh = GateMesh->GetStaticMesh();
    if (bStretchMeshToBlocker && Mesh)
    {
        const FBox Bounds = Mesh->GetBoundingBox();
        const FVector Size = Bounds.GetSize().ComponentMax(FVector(1.0f));
        const FVector Scale(BlockerThickness / Size.X, CellSize / Size.Y, Height / Size.Z);
        GateMesh->SetRelativeScale3D(Scale);
        GateMesh->SetRelativeLocation(FVector(0.0f, 0.0f, Height * 0.5f) - Bounds.GetCenter() * Scale);
    }
}

void AChainGate::Open()
{
    if (bOpen)
    {
        return;
    }
    bOpen = true;

    Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (bHideWhenOpen)
    {
        SetActorHiddenInGame(true);
    }

    UE_LOG(LogTemp, Log, TEXT("ChainGate: Open."));
    OnGateOpened();
}

void AChainGate::OnEntryOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    // Only the player, only once, and only through an open gate
    const APawn* Pawn = Cast<APawn>(OtherActor);
    if (bEntered || !bOpen || Pawn == nullptr || !Pawn->IsPlayerControlled())
    {
        return;
    }
    bEntered = true;

    // Its job is done. Nothing in the next area's start cell touches it after this.
    EntryTrigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    UE_LOG(LogTemp, Log, TEXT("ChainGate: Player entered the next area."));
    OnPlayerEnteredArea.Broadcast();
}