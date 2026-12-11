// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "LevelChunkCatalog.generated.h"

class AActor;
class UDisasterType;
class UDamageSet;

// What job a chunk does in a level. New roles go at the end so saved catalogs keep their values.
UENUM(BlueprintType)
enum class EChunkRole : uint8
{
    // A walkable street piece. Most chunks are this.
    Normal          UMETA(DisplayName = "Street"),

    // First cell of the level. The player starts here.
    Start           UMETA(DisplayName = "Start"),

    // Last cell of the main path
    Exit            UMETA(DisplayName = "Exit"),

    // A mission setpiece, like the shelter plaza. Only placed when a mission asks for it.
    Objective       UMETA(DisplayName = "Objective"),

    // A closed block with no openings, like buildings or a fenced lot. Fills empty cells between streets.
    Filler          UMETA(DisplayName = "Filler"),

    // Outer ring of the map, one side facing in. Tick that side's Open box.
    Border          UMETA(DisplayName = "Border"),

    // Outer ring corner. Tick the two sides whose corner points at the map, like North and East.
    BorderCorner    UMETA(DisplayName = "Border Corner")
};

// The shape of layout the generator builds
UENUM(BlueprintType)
enum class ELevelLayoutType : uint8
{
    // One winding path with side streets
    Linear  UMETA(DisplayName = "Linear"),

    // A full rectangle of city blocks
    Grid    UMETA(DisplayName = "Grid"),

    // A centre cell, usually the objective, with lanes going out in four directions
    Plaza   UMETA(DisplayName = "Plaza")
};

// Where in the map a chunk may go
UENUM(BlueprintType)
enum class EChunkPlacement : uint8
{
    // No limit
    Anywhere    UMETA(DisplayName = "Anywhere"),

    // Never next to the border
    Interior    UMETA(DisplayName = "Interior Only"),

    // Only next to the border
    Edge        UMETA(DisplayName = "Edge Only")
};

// A side of a cell or chunk, in the same order as the open mask bits. North is +X, East is +Y.
UENUM(BlueprintType)
enum class EChunkSide : uint8
{
    North,
    East,
    South,
    West
};

// One hand-built piece of street. Its map's origin is the cell centre and the floor top sits at Z 0.
USTRUCT(BlueprintType)
struct FLevelChunk
{
    GENERATED_BODY()

    // The chunk's map
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk)
    TSoftObjectPtr<UWorld> Level;

    // Start and Exit chunks are only used for the first and last cell of the main path
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk)
    EChunkRole Role = EChunkRole::Normal;

    // Open sides as built, before any turning. North is +X, East is +Y.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk)
    bool bOpenNorth = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk)
    bool bOpenEast = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk)
    bool bOpenSouth = false;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk)
    bool bOpenWest = false;

    // Higher is picked more often among the chunks that fit a cell
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk, meta = (ClampMin = "0.0"))
    float Weight = 1.0f;

    // Off keeps this chunk in its built facing only
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunk)
    bool bCanRotate = true;

    // Only used in missions that have one of these. Empty means any mission.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Tags, meta = (Categories = "Mission"))
    FGameplayTagContainer MissionTags;

    // What this chunk provides, like Objective.Shelter. A mission that needs one makes sure it's placed.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Tags, meta = (Categories = "Objective"))
    FGameplayTagContainer ObjectiveTags;

    // The art set this chunk belongs to, like Theme.Graybox
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Tags, meta = (Categories = "Theme"))
    FGameplayTagContainer ThemeTags;

    // Fewest times this chunk must appear in one level. 0 means it is optional.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Placement, meta = (ClampMin = "0"))
    int32 MinCount = 0;

    // Most times this chunk may appear in one level. 0 means no limit.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Placement, meta = (ClampMin = "0"))
    int32 MaxCount = 0;

    // Interior keeps it away from the map edge. Edge keeps it on the outside.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Placement)
    EChunkPlacement Placement = EChunkPlacement::Anywhere;

    // Fewest cells between this chunk and the start. Keeps big setpieces away from spawn.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Placement, meta = (ClampMin = "0"))
    int32 MinCellsFromStart = 0;

    // Layout types this chunk can be used in. Empty means all of them.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Placement)
    TArray<ELevelLayoutType> AllowedLayouts;


    // How many markers of each tag this chunk has, like Marker.SpawnerSpot = 2.
    // Filled in by Refresh Marker Counts on the catalog, so the generator can check spawn rules before loading anything.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Markers)
    TMap<FGameplayTag, int32> MarkerCounts;

    // Bit 0 North, 1 East, 2 South, 3 West
    uint8 GetOpenMask() const
    {
        return (bOpenNorth ? 1 : 0) | (bOpenEast ? 2 : 0) | (bOpenSouth ? 4 : 0) | (bOpenWest ? 8 : 0);
    }
};

UCLASS(BlueprintType)
class RAVENWATCH_API ULevelChunkCatalog : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:

    // Width of one square cell in cm. Every chunk is built to exactly this size.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunks, meta = (ClampMin = "100.0"))
    float CellSize = 4000.0f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunks)
    TArray<FLevelChunk> Chunks;

    // Opens each chunk's map and counts its Mission Markers by tag. Press again after adding, removing or retagging markers, then save.
    UFUNCTION(CallInEditor, Category = Chunks)
    void RefreshMarkerCounts();
};

// Something placed around a spawned actor that has to be cleared to reach it, like fires round a survivor
USTRUCT(BlueprintType)
struct FSpawnGuard
{
    GENERATED_BODY()

    // What to place, like BP_Fire_Medium or BP_Blocker_Door
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard)
    TSubclassOf<AActor> ActorClass;

    // Fewest to place, when Spacing is 0
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0"))
    int32 CountMin = 1;

    // Most to place, when Spacing is 0
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0"))
    int32 CountMax = 1;

    // Gap in cm between neighbours along the arc. Above 0 places as many as fill the arc, so a ring closes by itself.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float Spacing = 0.0f;

    // How far out from the actor, picked between these for each one
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard)
    FFloatInterval Distance = FFloatInterval(200.0f, 250.0f);

    // How much of a circle they cover, centred on the way in from the area's start. 360 is a full ring.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0", ClampMax = "360.0"))
    float ArcDegrees = 90.0f;

    // Each is turned up to this many degrees either way round the arc, so rings don't look stamped
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float AngleJitter = 8.0f;

    // Kept this far in front of a wall found between the actor and the spot. Closer than Distance Min skips the spot.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float WallGap = 60.0f;

    // Faces away from the actor, so a door's front looks out at the player and falls in toward the survivor
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard)
    bool bFaceOutward = true;

    // Turns tried either way round the actor when a spot has no room, before giving up on it
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0"))
    int32 Retries = 6;

    // Degrees turned on each try
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float RetryStep = 15.0f;

    // Above 0 only places it in a gap between walls no wider than this, like a doorway, and centres it there. 0 places it anywhere.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float GapWidthMax = 0.0f;
};

// One way a spawned actor can be guarded. Each actor picks one set by weight.
USTRUCT(BlueprintType)
struct FGuardSet
{
    GENERATED_BODY()

    // How likely this set is next to the others. An empty set with weight leaves some actors free.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float Weight = 1.0f;

    // Everything placed for this set
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard)
    TArray<FSpawnGuard> Guards;
};

// One kind of actor a mission places on chunk markers after the level is built,
// like survivors on SurvivorSpot markers or spawners on SpawnerSpot markers
USTRUCT(BlueprintType)
struct FMissionSpawnRule
{
    GENERATED_BODY()

    // What to spawn, like BP_Survivor or BP_BaseSpawner
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn)
    TSubclassOf<AActor> ActorClass;

    // Which markers this can go on, like Marker.SurvivorSpot
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn, meta = (Categories = "Marker"))
    FGameplayTag MarkerTag;

    // Fewest to place. Fewer are placed if there aren't enough markers, with a warning in the log.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn, meta = (ClampMin = "0"))
    int32 CountMin = 1;

    // Most to place
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn, meta = (ClampMin = "0"))
    int32 CountMax = 1;

    // Only use markers at least this many cells from the start cell
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn, meta = (ClampMin = "0"))
    int32 MinCellsFromStart = 0;

    // Only use markers at most this many cells from the start cell. 0 means no limit.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn, meta = (ClampMin = "0"))
    int32 MaxCellsFromStart = 0;

    // Most of these in any one cell, so they spread out. 0 means no limit.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn, meta = (ClampMin = "0"))
    int32 MaxPerCell = 0;

    // Height added above the marker. Characters are also lifted by their capsule so they don't start in the floor.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn)
    float HeightOffset = 0.0f;

    // Face a random direction. Off uses the marker's facing.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn)
    bool bRandomYaw = false;

    // Chance each free door room in the area gets one of these before any marker is used. The door is its guard.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawn, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float DoorRoomChance = 0.0f;

    // Fires, blockers and the like placed around each one. Each picks one set by weight. Empty places none.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard)
    TArray<FGuardSet> GuardSets;

    // How far down in cm to look for the ground under each one before placing guards
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float GuardGroundSearch = 1000.0f;

    // Height in cm above that ground where walls between it and each guard are looked for
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard, meta = (ClampMin = "0.0"))
    float GuardWallCheckHeight = 50.0f;

    // How far above and below a guard's spot in cm to look for ground to stand it on
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Guard)
    FFloatInterval GuardGroundDrop = FFloatInterval(-500.0f, 200.0f);
};

// Something left behind a chunk barrier's wall for the player to find
USTRUCT(BlueprintType)
struct FBarrierReward
{
    GENERATED_BODY()

    // Placed at the barrier's reward spot, like the loot chest
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier)
    TSubclassOf<AActor> ActorClass;

    // A value of 3 is picked three times as often as a value of 1. 0 skips it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier, meta = (ClampMin = "0.0"))
    float Weight = 1.0f;

    // Height added above the floor in a door room. A barrier's reward spot sets its own height.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier)
    float HeightOffset = 0.0f;
};

// How to build one mission's area of a level. Each Level Preset holds one.
// A chained mission's area is built from its own preset and joined onto the area before it.
USTRUCT(BlueprintType)
struct FLevelGenSettings
{
    GENERATED_BODY()

    // The shape of level to build
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = General)
    ELevelLayoutType LayoutType = ELevelLayoutType::Linear;

    // This mission's tags. Chunks tagged for other missions are left out. Chunks with no Mission Tags are always allowed.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Tags, meta = (Categories = "Mission"))
    FGameplayTagContainer MissionTags;

    // Objectives the level must contain, like Objective.Shelter
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Tags, meta = (Categories = "Objective"))
    FGameplayTagContainer RequiredObjectives;

    // Themes to build from. Empty means any theme.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Tags, meta = (Categories = "Theme"))
    FGameplayTagContainer Themes;

    // Cells from start to exit, both included
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Linear, meta = (ClampMin = "2", EditCondition = "LayoutType == ELevelLayoutType::Linear", EditConditionHides))
    int32 MainPathLength = 6;

    // Side streets grown off the path or lanes
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Branches, meta = (ClampMin = "0", EditCondition = "LayoutType != ELevelLayoutType::Grid", EditConditionHides))
    int32 BranchCount = 2;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Branches, meta = (ClampMin = "1", EditCondition = "LayoutType != ELevelLayoutType::Grid", EditConditionHides))
    int32 BranchLengthMin = 1;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Branches, meta = (ClampMin = "1", EditCondition = "LayoutType != ELevelLayoutType::Grid", EditConditionHides))
    int32 BranchLengthMax = 2;

    // Cells across, along X
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Grid, meta = (ClampMin = "2", EditCondition = "LayoutType == ELevelLayoutType::Grid", EditConditionHides))
    int32 GridWidth = 6;

    // Cells deep, along Y
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Grid, meta = (ClampMin = "2", EditCondition = "LayoutType == ELevelLayoutType::Grid", EditConditionHides))
    int32 GridHeight = 6;

    // Chance each cell becomes a closed Filler block, making city blocks. 0 means every cell is a street.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Grid, meta = (ClampMin = "0.0", ClampMax = "0.6", EditCondition = "LayoutType == ELevelLayoutType::Grid", EditConditionHides))
    float FillChance = 0.0f;

    // Share of the grid that must become connected streets. Smaller layouts are thrown out and tried again.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Grid, meta = (ClampMin = "0.1", ClampMax = "0.9", EditCondition = "LayoutType == ELevelLayoutType::Grid", EditConditionHides))
    float MinStreetShare = 0.3f;

    // Shortest lane out from the centre, in cells
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Plaza, meta = (ClampMin = "1", EditCondition = "LayoutType == ELevelLayoutType::Plaza", EditConditionHides))
    int32 LaneLengthMin = 2;

    // Longest lane out from the centre, in cells
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Plaza, meta = (ClampMin = "1", EditCondition = "LayoutType == ELevelLayoutType::Plaza", EditConditionHides))
    int32 LaneLengthMax = 3;

    // Chance to join two neighbouring street cells that aren't joined yet, making loops
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Variety, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float LoopChance = 0.0f;

    // Each time a chunk is used, its weight is multiplied by this for the rest of the level. 1 is off, 0.5 halves it.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Variety, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float RepeatPenalty = 1.0f;

    // Avoid placing the same chunk next to itself when another one fits
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Variety)
    bool bAvoidSameNeighbour = true;

    // Chance two unjoined neighbouring streets get a debris-blocked street between them. 0 is off.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Variety, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float BlockedStreetChance = 0.0f;

    // Chance each chunk barrier, like the one across a dead-end alley, is walled off. 0 is off.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float BarrierChance = 0.0f;

    // One is picked for behind each wall. Empty leaves nothing there.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Barrier)
    TArray<FBarrierReward> BarrierRewards;

    // Ground floor fronts of gutted buildings turned into breakable doors in this area
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors)
    FInt32Interval DoorCount = FInt32Interval(0, 0);

    // Fewest cm between two doors, so they spread through the area
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors, meta = (ClampMin = "0.0"))
    float DoorSpacing = 3000.0f;

    // Fires this close to the spot inside a door are taken away before anything is placed there
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors, meta = (ClampMin = "0.0"))
    float DoorRoomClearRadius = 250.0f;

    // One is picked for each door room nobody was placed in. Empty leaves it bare.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Doors)
    TArray<FBarrierReward> DoorRewards;

    // Actors placed on chunk markers once the chunks load, before the mission starts
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Spawns)
    TArray<FMissionSpawnRule> SpawnRules;

};

// Settings for the whole map, shared by every area on it. They live on the level generator.
USTRUCT(BlueprintType)
struct FMapGenSettings
{
    GENERATED_BODY()

    // The chunk set every area is built from
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunks)
    TObjectPtr<ULevelChunkCatalog> Catalog = nullptr;

    // Themes every area is built from, in place of each Level Preset's own. Empty leaves each preset's choice.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunks, meta = (Categories = "Theme"))
    FGameplayTagContainer Themes;

    // One is picked each run to have already torn through the city. Empty leaves the city as the chunks were built.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TArray<TObjectPtr<UDisasterType>> Disasters;

    // The damaged pieces and materials a disaster swaps in
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Damage)
    TObjectPtr<UDamageSet> DamageSet = nullptr;

    // Fill empty cells with Filler chunks and ring the map with Border chunks
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunks)
    bool bAddFillerAndBorder = true;

    // Spans a blocked street's gap, placed on the edge between the two cells and facing across it
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chunks)
    TSubclassOf<AActor> BlockedStreetClass;

    // Fresh layouts to try if one can't be filled with chunks
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Loading, meta = (ClampMin = "1"))
    int32 MaxAttempts = 20;

    // Seconds between navmesh checks after the chunks load
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Loading, meta = (ClampMin = "0.05"))
    float NavCheckInterval = 0.25f;

    // Start the mission anyway if the navmesh isn't done after this many seconds
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Loading, meta = (ClampMin = "1.0"))
    float MaxNavWait = 15.0f;

    // Seconds between each chunk appearing, to watch the level build. 0 loads everything at once.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Reveal, meta = (ClampMin = "0.0", ClampMax = "2.0"))
    float RevealStepTime = 0.0f;

    // Seconds after the start chunk before the rest start appearing, to get the camera ready
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Reveal, meta = (ClampMin = "0.0", ClampMax = "10.0", EditCondition = "RevealStepTime > 0", EditConditionHides))
    float RevealStartDelay = 3.0f;

    // How far past the outermost chunks the kill volume reaches, in cm
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Margins, meta = (ClampMin = "0.0"))
    float KillVolumeMargin = 4000.0f;

    // How far past the outermost chunks the navmesh bounds reach, in cm
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Margins, meta = (ClampMin = "0.0"))
    float NavBoundsMargin = 0.0f;

};