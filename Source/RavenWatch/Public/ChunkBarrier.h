// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ChunkBarrier.generated.h"

class UBoxComponent;
class UArrowComponent;

// A spot in a chunk that can be walled off, like the narrow end of a dead-end alley.
// The level generator rolls each one. A walled one switches off the markers in its box and leaves a reward behind the wall.
UCLASS()
class RAVENWATCH_API AChunkBarrier : public AActor
{
    GENERATED_BODY()

public:
    AChunkBarrier();

    // Placed here, facing the way the arrow points. Pick the wall that matches the chunk's buildings.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier)
    TSubclassOf<AActor> WallClass;

    // True when the point is inside the area the wall seals off
    bool Seals(const FVector& Point) const;

    // Where a reward goes behind the wall
    FTransform GetRewardTransform() const;

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Barrier)
    USceneComponent* SceneRoot;

    // Points the way the wall faces, out toward the street
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Barrier)
    UArrowComponent* Arrow;

    // The area behind the wall. Markers inside it are switched off when the wall goes up.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Barrier)
    UBoxComponent* SealedArea;

    // Where the reward is placed
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Barrier)
    USceneComponent* RewardSpot;
};
