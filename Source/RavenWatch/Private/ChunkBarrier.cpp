// Fill out your copyright notice in the Description page of Project Settings.

#include "ChunkBarrier.h"
#include "Components/BoxComponent.h"
#include "Components/ArrowComponent.h"

AChunkBarrier::AChunkBarrier()
{
    PrimaryActorTick.bCanEverTick = false;

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    SetRootComponent(SceneRoot);

    Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
    Arrow->SetupAttachment(SceneRoot);

    // Only marks out the area, so it never collides
    SealedArea = CreateDefaultSubobject<UBoxComponent>(TEXT("SealedArea"));
    SealedArea->SetupAttachment(SceneRoot);
    SealedArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SealedArea->SetCanEverAffectNavigation(false);
    SealedArea->SetBoxExtent(FVector(500.0f, 250.0f, 300.0f));
    SealedArea->SetRelativeLocation(FVector(-500.0f, 0.0f, 300.0f));

    RewardSpot = CreateDefaultSubobject<USceneComponent>(TEXT("RewardSpot"));
    RewardSpot->SetupAttachment(SceneRoot);
    RewardSpot->SetRelativeLocation(FVector(-800.0f, 0.0f, 0.0f));
}

bool AChunkBarrier::Seals(const FVector& Point) const
{
    const FVector Local = SealedArea->GetComponentTransform().InverseTransformPosition(Point);
    const FVector Extent = SealedArea->GetUnscaledBoxExtent();
    return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

FTransform AChunkBarrier::GetRewardTransform() const
{
    return RewardSpot->GetComponentTransform();
}
