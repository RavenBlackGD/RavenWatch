// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Breakable.h"
#include "DisasterDamage.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UNameGenerator;

// A fire a damage level can start, and how often it is picked
USTRUCT(BlueprintType)
struct FDamageFire
{
    GENERATED_BODY()

    // Placed in the gutted rooms, like BP_Fire_Small
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TSubclassOf<AActor> ActorClass;

    // A value of 3 is picked three times as often as a value of 1. 0 skips it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float Weight = 1.0f;
};

// How hard one level of damage hits the buildings and street around it
USTRUCT(BlueprintType)
struct FDamageLevel
{
    GENERATED_BODY()

    // Shown in the log with how many pieces it took
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    FName Name;

    // Scales how many wrecks, rubble piles, debris and bodies land here. 0 for none.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float ScatterScale = 1.0f;

    // Share of streetlights knocked over here
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float FallenLightChance = 0.0f;

    // Front pieces whose middle stands higher than this above the street come down. 0 keeps every floor.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float StandingHeight = 0.0f;

    // Building cores and roofs come down to this height above the street. 0 leaves them standing.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float CoreHeight = 0.0f;

    // Cores also come down to just above the fronts left standing in front of them, and their roofs fall in
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    bool bCoreToFronts = false;

    // How far cores pull back from their fronts, leaving gutted rooms with burnt floors between. 0 keeps them whole.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float CoreInset = 0.0f;

    // Rubble piles at the foot of each side of a building, and on top of a core that came down
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0"))
    int32 RubblePerSide = 0;

    // Free-standing rubble heaps through the inside of each building, per 100 square metres of its footprint
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float PileDensity = 0.0f;

    // Fires through the gutted rooms behind each front, per 10 metres of front. Needs Core Inset above 0.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage, meta = (ClampMin = "0.0"))
    float FiresPerTenMetres = 0.0f;

    // One is picked for each fire
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<FDamageFire> Fires;
};

// A clean front piece and what stands in its place as the damage rises
USTRUCT(BlueprintType)
struct FDamagedMesh
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TObjectPtr<UStaticMesh> Clean;

    // One for each level after Clean, lightest first. An empty entry takes the piece away at that level.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<TObjectPtr<UStaticMesh>> Damaged;

    // One for each level after Clean, like Damaged. An entry with a Broken mesh lets a ground floor piece become a door into the gutted room behind it.
    // Intact is the damaged piece as it stands, Broken the same piece with the doorway knocked through.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<FBreakableLook> Doors;
};

// A clean material, on building cores and roofs, and what it turns into as the damage rises
USTRUCT(BlueprintType)
struct FDamagedMaterial
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TObjectPtr<UMaterialInterface> Clean;

    // One for each level after Clean, lightest first. An empty entry leaves the material as it is at that level.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<TObjectPtr<UMaterialInterface>> Damaged;
};

// The damage levels a disaster leaves and the pieces and materials swapped in for each
UCLASS(BlueprintType)
class RAVENWATCH_API UDamageSet : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    // From Clean up to the worst. A disaster's centre gets the last level.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<FDamageLevel> Levels;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<FDamagedMesh> Meshes;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<FDamagedMaterial> Materials;

    // Burnt floors laid through gutted rooms. Built with the back edge on X = 0 running out along +X, centred on Y, top at 0.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage)
    TArray<TObjectPtr<UStaticMesh>> FloorMeshes;

    // Placed where a front piece picked for a door stood, and given that piece's door look
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors)
    TSubclassOf<ABreakable> DoorClass;

    // Walls and a ceiling closing the room behind each door, so the door is the only way in. Stretched to fit, and given the core's material.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors)
    TObjectPtr<UStaticMesh> RoomWallMesh;

    // How thick those walls and the ceiling are
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors, meta = (ClampMin = "1.0"))
    float RoomWallThickness = 20.0f;

    // How far the walls run into the core and the front, so no gap is left at either end
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors, meta = (ClampMin = "0.0"))
    float RoomWallOverlap = 15.0f;

    // Radius and half height of what must fit through a broken door. A door whose remains leave less is not used.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors)
    FVector2D DoorWayIn = FVector2D(45.0f, 90.0f);

    // How high off the street that test starts, so curbs and small debris the player steps over don't count
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors, meta = (ClampMin = "0.0"))
    float DoorStepUp = 30.0f;

    // Floors that fell from above a core that came down, built like FloorMeshes
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage)
    TArray<TObjectPtr<UStaticMesh>> FallenFloorMeshes;

    // Piles at the foot of a building, built with the back on X = 0 spilling out along +X
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage)
    TArray<TObjectPtr<UStaticMesh>> RubbleMeshes;

    // How far past a core's original face its rubble lands, out by the fronts
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage, meta = (ClampMin = "0.0"))
    float RubbleOffset = 35.0f;

    // Free-standing heaps for inside a building, centred on the pivot with the base at Z 0
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage)
    TArray<TObjectPtr<UStaticMesh>> PileMeshes;

    // How much each heap is scaled, picked between these
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage)
    FFloatInterval PileScale = FFloatInterval(0.8f, 1.25f);

    // How far each heap sinks into the floor it lies on, so its edge meets the floor
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage, meta = (ClampMin = "0.0"))
    float PileSink = 10.0f;

    // How far a core that came down stands above the fronts left in front of it
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage, meta = (ClampMin = "0.0"))
    float CoreAboveFronts = 40.0f;

    // Front pieces at least this tall start a storey, and each gutted storey gets a floor. Roofs are anything flatter.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wreckage, meta = (ClampMin = "1.0"))
    float MinStoreyHeight = 250.0f;

    // Front pieces belong to a core when they stand this close to it
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Support, meta = (ClampMin = "0.0"))
    float FrontReach = 200.0f;

    // Front pieces starting this close to the street stand on it
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Support, meta = (ClampMin = "0.0"))
    float GroundTolerance = 60.0f;

    // A front piece stands on one below it when that one reaches within this of its base
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Support, meta = (ClampMin = "0.0"))
    float SupportGap = 15.0f;

    // How much the piece below has to overlap it side to side to hold it up
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Support, meta = (ClampMin = "0.0"))
    float SupportOverlap = 10.0f;

    // How far the edges between levels wander, in levels, so the damage fades out raggedly instead of in rings
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Blend, meta = (ClampMin = "0.0"))
    float EdgeNoise = 0.7f;

    // Size of the wander, in cm
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Blend, meta = (ClampMin = "100.0"))
    float EdgeNoiseSize = 3000.0f;
};

// Something that came down on one spot, worst where it hit and fading out all round
USTRUCT(BlueprintType)
struct FDisasterImpact
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Impact, meta = (ClampMin = "0"))
    int32 MinCount = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Impact, meta = (ClampMin = "0"))
    int32 MaxCount = 1;

    // Everything this close to where it hit gets the worst level
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Impact, meta = (ClampMin = "0.0"))
    float CoreRadius = 1500.0f;

    // How far past the core the damage takes to fade back to Clean
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Impact, meta = (ClampMin = "100.0"))
    float Reach = 8000.0f;
};

// Something that tore along the ground, like a fight crashing through the streets
USTRUCT(BlueprintType)
struct FDisasterPath
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "0"))
    int32 MinCount = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "0"))
    int32 MaxCount = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "100.0"))
    float MinLength = 8000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "100.0"))
    float MaxLength = 16000.0f;

    // Length of each straight stretch before the path turns
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "100.0"))
    float StepLength = 2000.0f;

    // Most the path turns between stretches, in degrees
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "0.0", ClampMax = "180.0"))
    float MaxTurn = 35.0f;

    // Everything this close to the line gets the worst level
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "0.0"))
    float CoreWidth = 500.0f;

    // How far past the core the damage takes to fade back to Clean
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Path, meta = (ClampMin = "100.0"))
    float Reach = 2500.0f;
};

// What happened to the city before a run, and the marks it left
UCLASS(BlueprintType)
class RAVENWATCH_API UDisasterType : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Disaster)
    FText DisplayName;

    // What the dispatcher tells the player happened. Names from Briefing Names fill in, like {Hero}.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Disaster, meta = (MultiLine = true))
    FText Briefing;

    // Names made up for the briefing. The key is the name in braces, like Hero for {Hero}.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Disaster)
    TMap<FString, TObjectPtr<UNameGenerator>> BriefingNames;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Disaster)
    TArray<FDisasterImpact> Impacts;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Disaster)
    TArray<FDisasterPath> Paths;
};
