// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/Actor.h"
#include "ThemeScatter.generated.h"

class UStaticMesh;
class UMaterialInterface;

// Where on a dressed chunk a scattered piece may go, found by tracing it
UENUM(BlueprintType)
enum class EScatterSpot : uint8
{
    // Road with no curb close by
    Road,
    // Road beside a curb, lined up along it
    Curb,
    // Sidewalk with no wall close by
    Sidewalk,
    // Sidewalk against a wall, backed onto it
    WallFoot
};

// One kind of scattered mesh, like wrecked cars or rubble piles
USTRUCT(BlueprintType)
struct FScatterGroup
{
    GENERATED_BODY()

    // Shown in the log with how many were placed
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter)
    FName Name;

    // One is picked for each piece. Pieces line up with their X toward the curb or wall beside them.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter)
    TArray<TObjectPtr<UStaticMesh>> Meshes;

    // Places a piece may go
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter)
    TArray<EScatterSpot> Spots;

    // Pieces per chunk, picked between these
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter, meta = (ClampMin = "0"))
    int32 MinPerChunk = 0;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter, meta = (ClampMin = "0"))
    int32 MaxPerChunk = 2;

    // Closest a piece stands to anything already scattered, centre to centre
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter, meta = (ClampMin = "0.0"))
    float Spacing = 300.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter, meta = (ClampMin = "0.01"))
    float MinScale = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter, meta = (ClampMin = "0.01"))
    float MaxScale = 1.0f;

    // Most a piece turns off the curb or wall it lines up with. Pieces in the open turn any way.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter, meta = (ClampMin = "0.0", ClampMax = "180.0"))
    float MaxTurn = 15.0f;

    // Most a piece leans over, in degrees
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter, meta = (ClampMin = "0.0", ClampMax = "90.0"))
    float MaxTilt = 0.0f;

    // How far a piece sinks into the ground, so broken edges don't float
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter)
    float Sink = 0.0f;

    // Meshes with rebar or wires hanging under them, and how far above their lowest point the body rests. Unlisted meshes rest on their lowest point.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter)
    TMap<TObjectPtr<UStaticMesh>, float> RestHeights;

    // Keeps its collision and cuts the navmesh. Only placed against a curb or wall, where the road keeps its clear lane.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter)
    bool bBlocksPath = false;
};

// What a theme scatters over its chunks when a level is built
UCLASS(BlueprintType)
class RAVENWATCH_API UThemeScatter : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    // Random spots tried in each chunk for each group
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spots, meta = (ClampMin = "1"))
    int32 Tries = 120;

    // Height above the floor the downward traces start from
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spots, meta = (ClampMin = "100.0"))
    float TraceHeight = 5000.0f;

    // How far from a spot a curb or wall is looked for
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spots, meta = (ClampMin = "10.0"))
    float EdgeReach = 300.0f;

    // Height above a sidewalk that walls are looked for at, clear of benches and curbs
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spots, meta = (ClampMin = "10.0"))
    float WallProbeHeight = 100.0f;

    // Gap left between a piece and the curb or wall it lines up with
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spots, meta = (ClampMin = "0.0"))
    float EdgeGap = 15.0f;

    // How much of a piece's bounds must be clear of everything else, so it can still touch the ground and its neighbours
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spots, meta = (ClampMin = "0.1", ClampMax = "1.0"))
    float OverlapShrink = 0.85f;

    // Height off the ground the clear test starts at, so tilted or sunk pieces don't count the ground they sit in
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spots, meta = (ClampMin = "0.0"))
    float GroundClearance = 25.0f;

    // Open road a blocking piece always leaves, measured across from its far side
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "0.0"))
    float ClearLane = 450.0f;

    // Height the clear lane is tested at
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "1.0"))
    float LaneProbeHeight = 60.0f;

    // Nothing is scattered this close to any of these, like mission markers, chain gates and the player start
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path)
    TArray<TSubclassOf<AActor>> KeepClearOf;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "0.0"))
    float MarkerClearance = 400.0f;

    // Placed in order, so later groups fit round earlier ones
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Pieces)
    TArray<FScatterGroup> Groups;

    // Share of the kit's streetlights knocked over
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Streetlights, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float FallenLightChance = 0.4f;

    // How far over a fallen streetlight leans, in degrees from upright
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Streetlights, meta = (ClampMin = "0.0", ClampMax = "90.0"))
    float FallenLightMinLean = 70.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Streetlights, meta = (ClampMin = "0.0", ClampMax = "90.0"))
    float FallenLightMaxLean = 88.0f;

    // Posed bodies baked to static meshes, one picked for each body that lies down
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies)
    TArray<TObjectPtr<UStaticMesh>> LyingBodies;

    // One picked for each body that sits with its back to something
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies)
    TArray<TObjectPtr<UStaticMesh>> SittingBodies;

    // Put on every slot of a body. Empty keeps the mesh's own.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies)
    TObjectPtr<UMaterialInterface> BodyMaterial;

    // Places a body may lie or sit
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies)
    TArray<EScatterSpot> BodySpots;

    // Bodies per chunk, picked between these
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "0"))
    int32 MinBodies = 2;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "0"))
    int32 MaxBodies = 5;

    // Closest two bodies lie, centre to centre
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "0.0"))
    float BodySpacing = 120.0f;

    // Share of bodies that sit, where something stands close enough behind them to lean on
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float SitChance = 0.4f;

    // How far behind a sitting body a wall, wreck or pile is looked for
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "10.0"))
    float LeanReach = 120.0f;

    // Height the lean traces run at, about a sitting body's back
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "1.0"))
    float LeanProbeHeight = 50.0f;

    // Gap between a sitting body's root and what it leans on
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "0.0"))
    float SitBack = 30.0f;

    // Turn that brings the body mesh's front round onto its actor's X
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "-180.0", ClampMax = "180.0"))
    float BodyMeshYaw = -90.0f;

    // Share of lying bodies with others fallen near them
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float ClusterChance = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Bodies, meta = (ClampMin = "0.0"))
    float ClusterRadius = 220.0f;
};
