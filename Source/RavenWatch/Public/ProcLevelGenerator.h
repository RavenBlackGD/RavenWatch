// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelChunkCatalog.h"
#include "ThemeScatter.h"
#include "ProcLevelGenerator.generated.h"

class ULevelStreamingDynamic;
class AVolume;
class ANavMeshBoundsVolume;
class AChainGate;
class UMissionDefinition;
class AChunkSideStub;
class AChunkWalkEnd;
class AChunkEdgeFront;
class UStaticMesh;
class UMaterialInterface;
class UChunkThemeKit;
class ULevel;
class UDisasterType;
struct FDamageLevel;
class AStaticMeshActor;
class AMissionMarker;
struct FBreakableLook;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLevelReady);

// One mission's part of a generated map. The first mission is area 0 and each chained mission adds the next one.
USTRUCT()
struct FGeneratedArea
{
    GENERATED_BODY()

    // The mission played here. Null when no mission picked the level.
    UPROPERTY()
    TObjectPtr<UMissionDefinition> Mission;

    // The settings from this mission's Level Preset
    UPROPERTY()
    FLevelGenSettings Settings;

    // The gate from the area before into this one. Null for area 0.
    UPROPERTY()
    TObjectPtr<AChainGate> GateIn;

    // Catalog indexes of the chunks that fit this area's mission tags, theme and layout
    TArray<int32> UsableChunks;

    // This area's first cell, and the last cell of the area before it, side by side. Area 0 starts at (0, 0) with nothing before it.
    FIntPoint StartCell = FIntPoint::ZeroValue;
    FIntPoint JoinCell = FIntPoint::ZeroValue;

    // A Plaza area's centre cell, where its objectives go first. Unset for other layouts.
    TOptional<FIntPoint> Centre;

    // True once its spawn rules have run, so each area is only spawned once
    bool bSpawned = false;
};

// Place one in the shell map, on the floor where the start chunk should sit, with the PlayerStart on top
UCLASS()
class RAVENWATCH_API AProcLevelGenerator : public AActor
{
    GENERATED_BODY()

public:

    AProcLevelGenerator();

    // True once every chunk is in and the navmesh is built
    UFUNCTION(BlueprintPure, Category = Generation)
    bool IsLevelReady() const { return bLevelReady; }

    // The seed this run used. A mission's Fixed Seed set to it builds the same level again.
    UFUNCTION(BlueprintPure, Category = Generation)
    int32 GetUsedSeed() const { return UsedSeed; }

    // What tore through the city this run. Null when the map has no disasters.
    UFUNCTION(BlueprintPure, Category = Generation)
    UDisasterType* GetDisaster() const { return Disaster; }

    // Places an area's spawn rules and returns what it placed. Area 0 is placed when the level loads.
    // The game mode calls this for each later area when its mission starts. Each area only spawns once.
    UFUNCTION(BlueprintCallable, Category = Generation)
    TArray<AActor*> SpawnArea(int32 Area);

    // How many areas were built, one for the first mission and one more for each mission chained after it
    UFUNCTION(BlueprintPure, Category = Generation)
    int32 GetAreaCount() const { return Areas.Num(); }

    // Which area a point is in, counting from 0 for the first mission. -1 off the map.
    UFUNCTION(BlueprintPure, Category = Generation)
    int32 GetAreaAt(const FVector& Location) const;

    // World location of the middle of an area's start cell
    UFUNCTION(BlueprintPure, Category = Generation)
    FVector GetAreaStartLocation(int32 Area) const;

    // The mission played in an area. Null when there is no such area or no mission picked the level.
    UFUNCTION(BlueprintPure, Category = Generation)
    UMissionDefinition* GetAreaMission(int32 Area) const { return Areas.IsValidIndex(Area) ? Areas[Area].Mission.Get() : nullptr; }

    // The gate from the area before into this one. Null for area 0, or when there is no such area.
    UFUNCTION(BlueprintPure, Category = Generation)
    AChainGate* GetGateInto(int32 Area) const { return Areas.IsValidIndex(Area) ? Areas[Area].GateIn.Get() : nullptr; }

    // Fires once when the level is ready
    UPROPERTY(BlueprintAssignable, Category = Generation)
    FLevelReady OnLevelReady;

protected:

    virtual void BeginPlay() override;

    // Settings for the whole map. Each mission's area is shaped by its own Level Preset.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Map, meta = (ShowOnlyInnerProperties))
    FMapGenSettings Map;

    // The shell's kill volume, under the floor. Moved and stretched to fit under every generated level.
    UPROPERTY(EditInstanceOnly, Category = "Kill Plane")
    TObjectPtr<AVolume> KillVolume;

    // The shell's navmesh bounds. Moved and stretched over every generated level, so every walkable chunk gets a navmesh.
    UPROPERTY(EditInstanceOnly, Category = Navigation)
    TObjectPtr<ANavMeshBoundsVolume> NavBoundsVolume;

private:

    struct FCell
    {
        uint8 OpenMask = 0;
        EChunkRole Role = EChunkRole::Normal;

        // Steps along the streets from the start cell. INDEX_NONE until measured, or if it can't be reached.
        int32 DistanceFromStart = INDEX_NONE;

        // Which mission's area this cell is in, counting from 0 for the first mission
        uint8 Area = 0;

    };

    struct FPlacement
    {
        FIntPoint Cell = FIntPoint::ZeroValue;
        int32 Chunk = INDEX_NONE;
        int32 Turns = 0;
    };

    // A traced spot on a chunk and the curb or wall beside it, if any
    struct FScatterSpot
    {
        EScatterSpot Kind = EScatterSpot::Road;
        FVector Location = FVector::ZeroVector;
        // Toward the curb or wall, zero in the open
        FVector Edge = FVector::ZeroVector;
        float EdgeDistance = 0.0f;
    };

    void Generate();
    bool FilterChunks(const FLevelGenSettings& For, TArray<int32>& OutUsable) const;
    bool BuildLayout(FRandomStream& Stream);
    bool BuildStreets(FRandomStream& Stream, const FLevelGenSettings& For);
    bool JoinArea(FRandomStream& Stream, int32 Area, const TMap<FIntPoint, FCell>& Built, const TOptional<FIntPoint>& BuiltCentre);
    bool BuildLinear(FRandomStream& Stream, const FLevelGenSettings& For);
    bool BuildGrid(FRandomStream& Stream, const FLevelGenSettings& For);
    bool BuildPlaza(FRandomStream& Stream, const FLevelGenSettings& For);
    void AddLoops(FRandomStream& Stream, const FLevelGenSettings& For);
    void MeasureDistances();
    void AddFillerAndBorder();
    bool AssignObjectives(FRandomStream& Stream, int32 Area);
    bool GrowPath(FRandomStream& Stream, FIntPoint From, int32 Steps, TArray<FIntPoint>& OutPath);
    void Connect(const FIntPoint& A, const FIntPoint& B);
    bool PickChunks(FRandomStream& Stream, TArray<FPlacement>& OutPlacements) const;
    bool PickChunk(const FIntPoint& Key, const FCell& Cell, FRandomStream& Stream, const TArray<int32>& UseCounts, const TMap<FIntPoint, int32>& CellChunks, int32& OutChunk, int32& OutTurns) const;
    bool ChunkAllowedAt(int32 ChunkIndex, const FIntPoint& Key, const FCell& Cell, const TArray<int32>& UseCounts) const;
    bool SpawnRulesFit(const TArray<FPlacement>& Placements, int32 Area) const;
    FIntPoint AreaStartCell(int32 Area) const { return Areas.IsValidIndex(Area) ? Areas[Area].StartCell : FIntPoint::ZeroValue; }
    bool IsJoinCell(const FIntPoint& Key) const;
    bool IsEdgeCell(const FIntPoint& Key) const;
    void LoadChunks(const TArray<FPlacement>& Placements);
    void LoadChunk(const FPlacement& Placement);
    void RevealNextChunk();
    void FinishLoading();
    void ApplySpawnRules(int32 Area);
    // Picks one of the rule's guard sets by weight and places it around Target, trying another set if it finds no room
    void PlaceGuards(const FMissionSpawnRule& Rule, AActor* Target, int32 Area, FRandomStream& Stream);
    // Places one set on the side facing the way in. Returns how many went down.
    int32 PlaceGuardSet(const FMissionSpawnRule& Rule, const FGuardSet& Set, AActor* Target, int32 Area, FRandomStream& Stream);
    // Finds ground for one guard at this angle and distance, or false if there is no room
    bool FindGuardSpot(const FMissionSpawnRule& Rule, const FSpawnGuard& Guard,const FVector& Centre, float Yaw, float Reach, const FCollisionQueryParams& Params, FVector& OutSpot) const;
    void FacePlayerAlongStart();
    void PlaceGates();
    void PickBlockedStreets(FRandomStream& Stream);
    void PlaceBlockedStreets();
    void ShowEdgeFronts();
    void JoinEdgeWalks(const TArray<AChunkEdgeFront*>& Fronts) const;
    void CapEdgeWalks(const TArray<AChunkEdgeFront*>& Fronts, const TArray<AChunkEdgeFront*>& Shown) const;
    AChunkSideStub* FindSideStub(const FIntPoint& Cell, int32 WorldSide) const;
    void JoinWalkEnds();
    bool PlaceWalkJoin(const AChunkWalkEnd& End, float Step) const;
    AActor* SpawnWalkPiece(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, UMaterialInterface* Material) const;
    void PlaceDisaster(FRandomStream& Stream);
    const FDamageLevel* DamageAt(const FVector& Location) const;
    int32 DamageLevelAt(const FVector& Location) const;
    // A damaged front piece left standing, and which way its face looks
    struct FStandingPiece
    {
        TWeakObjectPtr<AActor> Actor;
        FBox Box;
        FVector Facing;
        const FBreakableLook* Door = nullptr;
    };

    // A front piece that can become a door, and the gutted room behind it
    struct FDoorRoom
    {
        TWeakObjectPtr<AActor> Piece;
        const FBreakableLook* Look = nullptr;
        FVector Room = FVector::ZeroVector;
        float Yaw = 0.0f;
        // Where the room meets the core, and how deep, wide and tall it is
        FVector Back = FVector::ZeroVector;
        float Depth = 0.0f;
        float HalfWidth = 0.0f;
        float Height = 0.0f;
        UMaterialInterface* WallMaterial = nullptr;
        int32 Area = INDEX_NONE;
        bool bFilled = false;
    };
    void ApplyDamage();
    void DropUnsupported(TArray<FStandingPiece>& Standing) const;
    bool WreckCore(AStaticMeshActor& Core, int32 Index, const TArray<FStandingPiece>& Standing, FRandomStream& Stream, TArray<FDoorRoom>& Doorways) const;
    void PlaceDoors(TArray<FDoorRoom>& Doorways);
    void CloseDoorRoom(const FDoorRoom& Room) const;
    bool LeavesWayIn(const FBreakableLook& Look, const FVector& Scale);
    bool IsRoomClear(const FDoorRoom& Room, const AActor& Piece) const;
    void FillDoorRooms(int32 Area);
    void ScatterChunks();
    void PlaceBarriers();
    void ScatterChunk(const ULevel& Level, const UChunkThemeKit& Kit, const UThemeScatter& Scatter, FRandomStream& Stream, const FVector& Centre, const TArray<FVector>& Clear, TMap<FName, int32>& Counts) const;
    TOptional<FScatterSpot> FindScatterSpot(const UChunkThemeKit& Kit, const UThemeScatter& Scatter, const FVector& Point) const;
    bool IsSpotFree(const FVector& Location, float Spacing, float Clearance, const TArray<FVector>& Taken, const TArray<FVector>& Clear) const;
    TOptional<FVector> PlaceScatterPiece(UStaticMesh& Mesh, const FScatterGroup& Group, const UThemeScatter& Scatter, const FScatterSpot& Spot, FRandomStream& Stream) const;
    TOptional<FVector> PlaceBody(const UThemeScatter& Scatter, const FVector& Location, FRandomStream& Stream) const;
    void FitKillVolume();
    void FitNavBounds();
    FVector2D FitVolumeToLayout(AVolume* Volume, float Margin) const;
    void CheckNavigation();

    TMap<FIntPoint, FCell> Cells;

    // Every area this run builds, in play order. Filled at the start of Generate.
    UPROPERTY()
    TArray<FGeneratedArea> Areas;

    // The centre cell of the Plaza area BuildStreets just made. Unset for other layouts.
    TOptional<FIntPoint> PlazaCentre;

    // Which objective each objective cell holds, so only a chunk providing it is picked there
    TMap<FIntPoint, FGameplayTag> ObjectiveCells;

    // Edges that get a blocked street, as a cell and the side (North or East) it shares with its neighbour
    TArray<TPair<FIntPoint, int32>> BlockedEdges;

    // Each cell's loaded chunk and how many quarter turns it was placed with, to find its side stubs once it's in
    TMap<FIntPoint, TWeakObjectPtr<ULevelStreamingDynamic>> CellLevels;
    TMap<FIntPoint, int32> CellTurns;

    UPROPERTY()
    TArray<TObjectPtr<ULevelStreamingDynamic>> LoadedChunks;

    // Actors the spawn rules placed
    UPROPERTY()
    TArray<TObjectPtr<AActor>> SpawnedActors;

    // Markers behind a barrier's wall. Spawn rules skip them.
    TSet<const AMissionMarker*> SealedMarkers;

    // Doors placed into gutted buildings, and whether anything has gone in behind each yet
    TArray<FDoorRoom> DoorRooms;

    FTimerHandle NavTimer;

    // Chunks still to load, in reveal order, and the next one up
    TArray<FPlacement> PendingPlacements;
    int32 NextReveal = 0;
    FTimerHandle RevealTimer;
    float NavWaitStart;
    float ChunkWaitStart = -1.0f;
    bool bChunksSettled = false;
    int32 UsedSeed;
    bool bLevelReady;

    // The disaster picked this run and the lines it left, each a single point for an impact
    struct FDisasterMark
    {
        TArray<FVector2D> Points;
        float Core = 0.0f;
        float Reach = 1.0f;
    };
    UPROPERTY()
    TObjectPtr<UDisasterType> Disaster;
    TArray<FDisasterMark> DisasterMarks;
    FVector2D DamageNoiseOffset = FVector2D::ZeroVector;
};