// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ChunkThemeKit.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UThemeScatter;

// One row of pieces across a building front, set at a height above the street
USTRUCT(BlueprintType)
struct FFrontRow
{
    GENERATED_BODY()

    // Height of the row's base above the street
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Row)
    float Height = 0.0f;

    // Pieces cycled across the bays
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Row)
    TArray<TObjectPtr<UStaticMesh>> Pieces;
};

// A building front made of bays. Pieces face +X with their back on the wall line.
UCLASS(BlueprintType)
class RAVENWATCH_API UBuildingFrontStyle : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    // Width of one bay. Bays are stretched a little to fill the wall exactly.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front, meta = (ClampMin = "100.0"))
    float BayWidth = 500.0f;

    // Rows from the ground floor up to the roof trim. The first row is the ground floor.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front)
    TArray<FFrontRow> Rows;

    // Ground floor pieces with a door. Each front gets at least one.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front)
    TArray<TObjectPtr<UStaticMesh>> DoorPieces;

    // Pillar placed at every bay edge, stacked to the roof. Optional.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front)
    TObjectPtr<UStaticMesh> Pillar;

    // How far apart stacked pillars are
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front, meta = (ClampMin = "1.0"))
    float PillarStep = 600.0f;

    // Height of the building core behind the front, where the roof sits
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front, meta = (ClampMin = "100.0"))
    float RoofHeight = 1200.0f;

    // Turn applied to every piece first, for sets built facing another way than +X with their width along Y
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front, meta = (ClampMin = "-180.0", ClampMax = "180.0"))
    float PieceYaw = 0.0f;

    // Repeats the last row up the front to the top of the block, stretched so the floors fill it exactly
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front)
    bool bStackLastRow = false;

    // Run along the top edge of the front, above the last row. Empty for none.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Front)
    TArray<TObjectPtr<UStaticMesh>> TopTrim;
};

// How one art theme dresses a graybox chunk, from the street surface to the building fronts
UCLASS(BlueprintType)
class RAVENWATCH_API UChunkThemeKit : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    // The theme chunks dressed with this kit are tagged with
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Theme, meta = (Categories = "Theme"))
    FGameplayTag Theme;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UMaterialInterface> RoadMaterial;

    // Sidewalk width out from the building fronts
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street, meta = (ClampMin = "0.0"))
    float SidewalkWidth = 200.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street, meta = (ClampMin = "1.0"))
    float SidewalkHeight = 15.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UMaterialInterface> SidewalkMaterial;

    // Curb piece along the street edge of each sidewalk, facing the road
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> Curb;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street, meta = (ClampMin = "1.0"))
    float CurbSpacing = 500.0f;

    // Outer corner sidewalk and curb, built with the block's corner at its origin and the block in -X -Y
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> OuterCorner;

    // Inner corner sidewalk and curb, built with the corner at its origin and the buildings on its -X and -Y sides
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> InnerCorner;

    // Sidewalk that dips to the road at a crossing, built along +X with the road on +Y
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> CurbRamp;

    // Outer corner with a ramp toward each crossing, built like OuterCorner
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> CornerRamp;

    // Crossings this wide or less, front to front, get ramps on both sides instead of curb ends
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street, meta = (ClampMin = "100.0"))
    float RampCrossingWidth = 1200.0f;

    // Sidewalks meeting across a chunk edge with their fronts this far apart or less get a slab joining them
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street, meta = (ClampMin = "0.0"))
    float WalkJoinMaxStep = 1000.0f;

    // Sidewalk and curb bending out across a chunk edge to a front WalkJogStep further out, built with this block's front on its Y axis, the edge on its X axis and the next block in -Y
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> WalkJog;

    // The step WalkJog was built for, joins within half a curb's width of it use the piece
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street, meta = (ClampMin = "0.0"))
    float WalkJogStep = 300.0f;

    // Rounded end closing off a sidewalk that stops, built with the end of the front line at its origin, the road along +X and the sidewalk's run carrying on past it along +Y
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> WalkCap;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street)
    TObjectPtr<UStaticMesh> Streetlight;

    // Streetlights go on alternate sides of the street, about this far apart
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Street, meta = (ClampMin = "100.0"))
    float StreetlightSpacing = 2000.0f;

    // Wrecks, rubble, fallen streetlights and bodies scattered over this theme's chunks when a level is built. Empty for none.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Scatter)
    TObjectPtr<UThemeScatter> Scatter;

    // Building fronts to pick from. Neighbouring buildings get different styles.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings)
    TArray<TObjectPtr<UBuildingFrontStyle>> Styles;

    // Materials for the building cores, picked per building
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings)
    TArray<TObjectPtr<UMaterialInterface>> CoreMaterials;

    // Laid as a thin cap on top of every building core, so roofs don't show the wall material
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings)
    TObjectPtr<UMaterialInterface> RoofMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings, meta = (ClampMin = "1.0"))
    float RoofThickness = 10.0f;

    // How far the cores sit behind the fronts, so the two never overlap
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings, meta = (ClampMin = "0.0"))
    float CoreInset = 30.0f;

    // How far the fronts sit back from the graybox wall line. The sidewalk widens to meet them.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings, meta = (ClampMin = "0.0"))
    float FrontSetback = 100.0f;

    // Depth scale for front pieces and pillars. Below 1 pulls trims, awnings and sills in toward the wall.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings, meta = (ClampMin = "0.1", ClampMax = "1.0"))
    float FrontDepthScale = 0.5f;

    // Blocks thinner than this behind a closed gap keep their graybox wall and get no front there
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Buildings, meta = (ClampMin = "0.0"))
    float MinRevealDepth = 500.0f;
};
