// Fill out your copyright notice in the Description page of Project Settings.

#include "ExitZone.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"

AExitZone::AExitZone()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

    // Notices pawns only, so shots fired through it aren't caught
    Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
    Trigger->SetupAttachment(RootComponent);
    Trigger->SetCollisionObjectType(ECC_WorldDynamic);
    Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
    Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Trigger->SetCanEverAffectNavigation(false);

    // Only for looks
    ZoneMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ZoneMesh"));
    ZoneMesh->SetupAttachment(RootComponent);
    ZoneMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ZoneMesh->SetCanEverAffectNavigation(false);
}

void AExitZone::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);

    FitToSize();
}

void AExitZone::BeginPlay()
{
    Super::BeginPlay();

    Trigger->OnComponentBeginOverlap.AddDynamic(this, &AExitZone::OnTriggerOverlap);
}

void AExitZone::FitToSize()
{
    const FVector Half = ZoneSize * 0.5f;

    // Centred on the marker across the floor, standing up from it
    Trigger->SetBoxExtent(Half);
    Trigger->SetRelativeLocation(FVector(0.0f, 0.0f, Half.Z));

    // Stretch the look over the trigger, wherever the mesh's pivot is
    const UStaticMesh* Mesh = ZoneMesh->GetStaticMesh();
    if (bStretchMeshToZone && Mesh)
    {
        const FBox Bounds = Mesh->GetBoundingBox();
        const FVector Size = Bounds.GetSize().ComponentMax(FVector(1.0f));
        const FVector Scale = ZoneSize / Size;
        ZoneMesh->SetRelativeScale3D(Scale);
        ZoneMesh->SetRelativeLocation(FVector(0.0f, 0.0f, Half.Z) - Bounds.GetCenter() * Scale);
    }
}

bool AExitZone::IsPlayerInside() const
{
    TArray<AActor*> Inside;
    Trigger->GetOverlappingActors(Inside, APawn::StaticClass());
    return Inside.ContainsByPredicate([](const AActor* Actor)
        {
            const APawn* Pawn = Cast<APawn>(Actor);
            return Pawn && Pawn->IsPlayerControlled();
        });
}

void AExitZone::OnTriggerOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
    const APawn* Pawn = Cast<APawn>(OtherActor);
    if (Pawn == nullptr || !Pawn->IsPlayerControlled())
    {
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("ExitZone: Player reached %s."), *GetName());
    OnPlayerReached.Broadcast(this);
}

bool AExitZone::IsActorInside(const AActor* Actor) const
{
    return Actor && Trigger->IsOverlappingActor(Actor);
}
