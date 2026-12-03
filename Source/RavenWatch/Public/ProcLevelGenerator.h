// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LevelChunkCatalog.h"
#include "ProcLevelGenerator.generated.h"

class ULevelStreamingDynamic;
class AVolume;
class ANavMeshBoundsVolume;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLevelReady);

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

    // The seed this run used. Put it in Seed to get the same level again.
    UFUNCTION(BlueprintPure, Category = Generation)
    int32 GetUsedSeed() const { return UsedSeed; }

    // Fires once when the level is ready
    UPROPERTY(BlueprintAssignable, Category = Generation)
    FLevelReady OnLevelReady;

protected:

    virtual void BeginPlay() override;

    // What to build when the game mode doesn't say. Used for testing in the shell.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Generation)
    FLevelGenSettings Settings;

    // The shell's kill volume, under the floor. Moved and stretched to fit under every generated level.
    UPROPERTY(EditInstanceOnly, Category = "Kill Plane")
    TObjectPtr<AVolume> KillVolume;

    // How far past the outermost chunks the kill volume reaches, in cm
    UPROPERTY(EditAnywhere, Category = "Kill Plane", meta = (ClampMin = "0.0"))
    float KillVolumeMargin = 4000.0f;

    // The shell's navmesh bounds. Moved and stretched over every generated level, so every walkable chunk gets a navmesh.
    UPROPERTY(EditInstanceOnly, Category = Navigation)
    TObjectPtr<ANavMeshBoundsVolume> NavBoundsVolume;

    // How far past the outermost chunks the navmesh bounds reach, in cm
    UPROPERTY(EditAnywhere, Category = Navigation, meta = (ClampMin = "0.0"))
    float NavBoundsMargin = 0.0f;

private:

    struct FCell
    {
        uint8 OpenMask = 0;
        EChunkRole Role = EChunkRole::Normal;

        // Steps along the streets from the start cell. INDEX_NONE until measured, or if it can't be reached.
        int32 DistanceFromStart = INDEX_NONE;
    };

    struct FPlacement
    {
        FIntPoint Cell = FIntPoint::ZeroValue;
        int32 Chunk = INDEX_NONE;
        int32 Turns = 0;
    };

    void Generate();
    bool FilterChunks();
    bool BuildLayout(FRandomStream& Stream);
    bool BuildLinear(FRandomStream& Stream);
    bool BuildGrid(FRandomStream& Stream);
    bool BuildPlaza(FRandomStream& Stream);
    void AddLoops(FRandomStream& Stream);
    void MeasureDistances();
    void AddFillerAndBorder();
    bool AssignObjectives(FRandomStream& Stream);
    bool GrowPath(FRandomStream& Stream, FIntPoint From, int32 Steps, TArray<FIntPoint>& OutPath);
    void Connect(const FIntPoint& A, const FIntPoint& B);
    bool PickChunks(FRandomStream& Stream, TArray<FPlacement>& OutPlacements) const;
    bool PickChunk(const FIntPoint& Key, const FCell& Cell, FRandomStream& Stream, const TArray<int32>& UseCounts, const TMap<FIntPoint, int32>& CellChunks, int32& OutChunk, int32& OutTurns) const;
    bool ChunkAllowedAt(int32 ChunkIndex, const FIntPoint& Key, const FCell& Cell, const TArray<int32>& UseCounts) const;
    bool SpawnRulesFit(const TArray<FPlacement>& Placements) const;
    bool IsEdgeCell(const FIntPoint& Key) const;
    void LoadChunks(const TArray<FPlacement>& Placements);
    void LoadChunk(const FPlacement& Placement);
    void RevealNextChunk();
    void FinishLoading();
    void ApplySpawnRules();
    void FacePlayerAlongStart();
    void FitKillVolume();
    void FitNavBounds();
    FVector2D FitVolumeToLayout(AVolume* Volume, float Margin) const;
    void CheckNavigation();

    TMap<FIntPoint, FCell> Cells;

    // Catalog indexes of the chunks that fit this mission's tags, theme and layout
    TArray<int32> UsableChunks;

    // The Plaza layout's centre cell, where objectives go first. Unset for other layouts.
    TOptional<FIntPoint> PlazaCentre;

    // Which objective each objective cell holds, so only a chunk providing it is picked there
    TMap<FIntPoint, FGameplayTag> ObjectiveCells;

    // The settings this run is using, copied at the start of Generate
    UPROPERTY()
    FLevelGenSettings Active;

    UPROPERTY()
    TArray<TObjectPtr<ULevelStreamingDynamic>> LoadedChunks;

    // Actors the spawn rules placed
    UPROPERTY()
    TArray<TObjectPtr<AActor>> SpawnedActors;

    FTimerHandle NavTimer;

    // Chunks still to load, in reveal order, and the next one up
    TArray<FPlacement> PendingPlacements;
    int32 NextReveal = 0;
    FTimerHandle RevealTimer;
    float NavWaitStart;
    int32 UsedSeed;
    bool bLevelReady;
};