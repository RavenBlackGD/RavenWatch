// Fill out your copyright notice in the Description page of Project Settings.


#include "ChunkSideStub.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AChunkSideStub::AChunkSideStub()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AChunkSideStub::BeginPlay()
{
    Super::BeginPlay();

    for (AActor* Piece : Reveal)
    {
        if (IsValid(Piece))
        {
            Piece->SetActorHiddenInGame(true);
            Piece->SetActorEnableCollision(false);
        }
    }
}

void AChunkSideStub::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();

#if WITH_EDITOR
    // Only the editor's own world, never PIE or a packaged game
    const UWorld* World = GetWorld();
    if (World == nullptr || World->IsGameWorld())
    {
        return;
    }

    for (AActor* Piece : Reveal)
    {
        if (IsValid(Piece))
        {
            Piece->SetIsTemporarilyHiddenInEditor(true);
        }
    }
#endif
}

void AChunkSideStub::OpenGap()
{
    for (AActor* Piece : Fill)
    {
        if (IsValid(Piece))
        {
            Piece->Destroy();
        }
    }
    Fill.Reset();

    for (AActor* Piece : Reveal)
    {
        if (IsValid(Piece) && !IsWaitingOnAnotherGap(Piece))
        {
            Piece->SetActorHiddenInGame(false);
            Piece->SetActorEnableCollision(true);
        }
    }
    Reveal.Reset();

    Destroy();
}

bool AChunkSideStub::IsWaitingOnAnotherGap(const AActor* Piece) const
{
    for (TActorIterator<AChunkSideStub> It(GetWorld()); It; ++It)
    {
        if (*It != this && It->GetLevel() == GetLevel() && It->Reveal.Contains(Piece))
        {
            return true;
        }
    }
    return false;
}

AChunkEdgeFront::AChunkEdgeFront()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AChunkEdgeFront::BeginPlay()
{
    Super::BeginPlay();

    for (AActor* Piece : Pieces)
    {
        if (IsValid(Piece))
        {
            Piece->SetActorHiddenInGame(true);
            Piece->SetActorEnableCollision(false);
        }
    }
    for (AActor* Piece : WalkPieces)
    {
        if (IsValid(Piece))
        {
            Piece->SetActorHiddenInGame(true);
            Piece->SetActorEnableCollision(false);
        }
    }
}

bool AChunkEdgeFront::IsClear() const
{
    return IsSpaceClear(ClearExtent.X * 2.0f);
}

bool AChunkEdgeFront::IsWalkClear() const
{
    return IsSpaceClear(WalkDepth);
}

bool AChunkEdgeFront::IsSpaceClear(float Depth) const
{
    // The wall sits at the back of the clear space, so the box grows out from there
    const FVector Half(Depth * 0.5f, ClearExtent.Y, ClearExtent.Z);
    const FVector LocalCentre(Depth * 0.5f - ClearExtent.X, 0.0f, 0.0f);
    const FVector Centre = GetActorTransform().TransformPosition(LocalCentre);

    // A walled yard counts as built on, so the buildings beside it keep their backs to it
    const FBox Space = FBox(LocalCentre - Half, LocalCentre + Half).TransformBy(GetActorTransform());
    for (TActorIterator<AChunkYard> It(GetWorld()); It; ++It)
    {
        const FVector YardCentre = It->GetActorLocation();
        if (Space.Intersect(FBox(YardCentre - It->Extent, YardCentre + It->Extent)))
        {
            return false;
        }
    }

    FCollisionQueryParams Params(SCENE_QUERY_STAT(ChunkEdgeFront), false, this);
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    if (GetWorld()->OverlapAnyTestByObjectType(Centre, GetActorQuat(), Objects, FCollisionShape::MakeBox(Half), Params))
    {
        return false;
    }

    // Open ground, not the void past the level's edge
    FHitResult Hit;
    const FVector Below = Centre - FVector(0.0f, 0.0f, ClearExtent.Z + GroundDepth);
    return GetWorld()->LineTraceSingleByObjectType(Hit, Centre, Below, Objects, Params);
}

void AChunkEdgeFront::Show()
{
    for (AActor* Piece : Pieces)
    {
        if (IsValid(Piece))
        {
            Piece->SetActorHiddenInGame(false);
            Piece->SetActorEnableCollision(true);
        }
    }
}

void AChunkEdgeFront::ShowWalk()
{
    for (AActor* Piece : WalkPieces)
    {
        if (IsValid(Piece))
        {
            Piece->SetActorHiddenInGame(false);
            Piece->SetActorEnableCollision(true);
        }
    }
}

AChunkYard::AChunkYard()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

AChunkWalkEnd::AChunkWalkEnd()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}