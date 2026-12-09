// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelChunkCatalog.h"
#include "ChunkSideStub.generated.h"

class UChunkThemeKit;
class UStaticMesh;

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

    // In the editor, hides the Reveal actors from the viewport so the chunk is seen with its gap closed
    virtual void PostRegisterAllComponents() override;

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

    // The front pieces along this stretch of wall
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Edge)
    TArray<TObjectPtr<AActor>> Pieces;

    // The sidewalk and curb pieces in front of the wall, shown on their own when only their strip is clear
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Edge)
    TArray<TObjectPtr<AActor>> WalkPieces;

    // How far out from the wall the sidewalk and curb reach
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Edge, meta = (ClampMin = "0.0"))
    float WalkDepth = 300.0f;

    // Kit the sidewalk was dressed with, for the inner corner where it meets another edge front's sidewalk
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Edge)
    TObjectPtr<UChunkThemeKit> Kit;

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

    // True when the sidewalk strip alone is open, with no yard and ground below
    bool IsWalkClear() const;

    // Shows the front pieces
    void Show();

    // Shows the sidewalk and curb pieces
    void ShowWalk();

private:

    // Tests a box out from the wall, starting at the wall and reaching Depth
    bool IsSpaceClear(float Depth) const;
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

// The end of a sidewalk that runs off the chunk's edge, on its front line. The generator joins it to the next chunk's sidewalk when their fronts don't line up.
UCLASS()
class RAVENWATCH_API AChunkWalkEnd : public AActor
{
    GENERATED_BODY()

public:

    AChunkWalkEnd();

    // Kit the sidewalk was dressed with, for the join's curb, material and height
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk)
    TObjectPtr<UChunkThemeKit> Kit;

    // Mesh the join's slab is scaled from, the same one the sidewalk slabs use
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk)
    TObjectPtr<UStaticMesh> SlabMesh;

    // Front of the sidewalk to the curb's road edge
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk, meta = (ClampMin = "1.0"))
    float Depth = 300.0f;

    // Width of the curb along the road edge
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk, meta = (ClampMin = "0.0"))
    float CurbWidth = 100.0f;

    // 1 when the road is to this actor's right, -1 when it is to its left
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk)
    float RoadSide = 1.0f;

    // The last sidewalk depth of curb before the edge, hidden when a join covers it
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk)
    TArray<TObjectPtr<AActor>> EndCurb;

    // The curb behind EndCurb, out to an inner corner's length from the edge, hidden when the join bends in with an inner corner
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk)
    TArray<TObjectPtr<AActor>> InnerCurb;

    // The slab over that same length, hidden along with it
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = Walk)
    TArray<TObjectPtr<AActor>> EndWalk;

    // Along the sidewalk, out across the chunk's edge
    FVector Out() const { return GetActorForwardVector(); }

    // From the front toward the road
    FVector Road() const { return GetActorRightVector() * RoadSide; }
};