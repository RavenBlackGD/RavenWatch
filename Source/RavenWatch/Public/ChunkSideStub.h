// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelChunkCatalog.h"
#include "ChunkSideStub.generated.h"

// One closed side of a chunk. Opening it for a blocked street removes the Fill pieces.
UCLASS()
class RAVENWATCH_API AChunkSideStub : public AActor
{
    GENERATED_BODY()

public:

    AChunkSideStub();

    // The side this stub is on, as the chunk was built. North is +X, East is +Y.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Stub)
    EChunkSide Side = EChunkSide::North;

    // The building pieces filling the gap. Removed when this side becomes a blocked street.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Stub)
    TArray<TObjectPtr<AActor>> Fill;

    // Hidden until the gap opens, like the side street's walls. A piece shared with another stub waits for both gaps.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Stub)
    TArray<TObjectPtr<AActor>> Reveal;

    // Hides the Reveal actors until the gap opens
    virtual void BeginPlay() override;

    // Removes the Fill pieces, shows the Reveal pieces no other closed gap holds, then removes this stub
    void OpenGap();

private:

    // True when another stub in this chunk still has the piece in its Reveal list
    bool IsWaitingOnAnotherGap(const AActor* Piece) const;
};

// A building front on the chunk's edge, shown only when the space in front is open once every chunk is in
UCLASS()
class RAVENWATCH_API AChunkEdgeFront : public AActor
{
    GENERATED_BODY()

public:

    AChunkEdgeFront();

    // The front, sidewalk and curb pieces along this stretch of wall
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Edge)
    TArray<TObjectPtr<AActor>> Pieces;

    // Half size of the space in front of the wall that must be clear, centred on this actor. X points out from the wall.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Edge)
    FVector ClearExtent = FVector(275.0f, 500.0f, 300.0f);

    // How far below that space the street must be, so walls on the outside of the level stay bare
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Edge, meta = (ClampMin = "0.0"))
    float GroundDepth = 200.0f;

    // Hides the pieces until the generator checks the space in front
    virtual void BeginPlay() override;

    // True when the space in front is open street, with no yard and ground below
    bool IsClear() const;

    // Shows the pieces
    void Show();
};

// Open ground walled off from the street, like an empty lot. Edge fronts of the chunks next door stay bare when they face one.
UCLASS()
class RAVENWATCH_API AChunkYard : public AActor
{
    GENERATED_BODY()

public:

    AChunkYard();

    // Half size of the yard, centred on this actor
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Yard)
    FVector Extent = FVector(500.0f, 500.0f, 300.0f);
};