// Fill out your copyright notice in the Description page of Project Settings.


#include "ProcLevelGenerator.h"
#include "RavenGameMode.h"
#include "LevelGenPreset.h"
#include "MissionMarker.h"
#include "CodeGameInstance.h"
#include "MissionDefinition.h"
#include "ChainGate.h"
#include "ChunkSideStub.h"
#include "ChunkThemeKit.h"
#include "DisasterDamage.h"
#include "Survivor.h"
#include "ChunkBarrier.h"
#include "Breakable.h"
#include "HazardZone.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/CollisionProfile.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Volume.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace
{
    // North, East, South, West. Bit i of an open mask means side i is open.
    const FIntPoint Directions[4] = { FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1) };

    // Turning a chunk 90 degrees moves each open side one step clockwise
    uint8 RotateMask(uint8 Mask, int32 Turns)
    {
        Turns %= 4;
        return static_cast<uint8>(((Mask << Turns) | (Mask >> (4 - Turns))) & 0xF);
    }

    // Fixed order so the same seed always gives the same level
    void SortCells(TArray<FIntPoint>& Cells)
    {
        Cells.Sort([](const FIntPoint& A, const FIntPoint& B)
            {
                return A.X < B.X || (A.X == B.X && A.Y < B.Y);
            });
    }

    // Every turn that lines a chunk's open sides up with a cell's
    void FitTurns(const FLevelChunk& Chunk, uint8 CellMask, TArray<int32, TInlineAllocator<4>>& OutTurns)
    {
        OutTurns.Reset();
        const int32 TurnsAllowed = Chunk.bCanRotate ? 4 : 1;
        for (int32 Turns = 0; Turns < TurnsAllowed; ++Turns)
        {
            if (RotateMask(Chunk.GetOpenMask(), Turns) == CellMask)
            {
                OutTurns.Add(Turns);
            }
        }
    }

    // Steps along the streets from the area's start. Filler and border cells aren't on the streets, so they count straight grid steps from it.
    int32 CellsFromStart(const FIntPoint& Key, int32 DistanceFromStart, const FIntPoint& AreaStart)
    {
        return DistanceFromStart != INDEX_NONE ? DistanceFromStart : FMath::Abs(Key.X - AreaStart.X) + FMath::Abs(Key.Y - AreaStart.Y);
    }
}

AProcLevelGenerator::AProcLevelGenerator()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

    // Map settings defaults live in FMapGenSettings, area settings in FLevelGenSettings
    NavWaitStart = 0.0f;
    UsedSeed = 0;
    bLevelReady = false;
}

void AProcLevelGenerator::BeginPlay()
{
    Super::BeginPlay();

    // Wait one frame so the chunks' actors start play like any other level's
    GetWorldTimerManager().SetTimerForNextTick(this, &AProcLevelGenerator::Generate);
}

void AProcLevelGenerator::Generate()
{
    if (Map.Catalog == nullptr || Map.Catalog->Chunks.Num() == 0)
    {
        UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: No chunk catalog set. Nothing will load."));
        return;
    }

    const ARavenGameMode* GameMode = GetWorld()->GetAuthGameMode<ARavenGameMode>();
    UCodeGameInstance* GameInstance = GetGameInstance<UCodeGameInstance>();
    UMissionDefinition* Mission = GameInstance ? GameInstance->GetCurrentMission() : nullptr;

    // Only use the mission if this level is running its game mode, so a leftover mission never builds the wrong map
    if (Mission != nullptr && (GameMode == nullptr || Mission->GameMode.Get() != GameMode->GetClass()))
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Mission %s is for a different game mode. Ignoring it."), *Mission->GetName());
        Mission = nullptr;
    }

    // The mission picked in the selector wins, then the game mode's preset
    const ULevelGenPreset* Preset = nullptr;
    FString SettingsSource;
    if (Mission != nullptr && Mission->LevelPreset != nullptr)
    {
        Preset = Mission->LevelPreset;
        SettingsSource = FString::Printf(TEXT("preset %s from mission %s"), *Preset->GetName(), *Mission->GetName());
    }
    else if (GameMode != nullptr && GameMode->GetDefaultLevelPreset() != nullptr)
    {
        Preset = GameMode->GetDefaultLevelPreset();
        SettingsSource = FString::Printf(TEXT("preset %s on game mode %s"), *Preset->GetName(), *GameMode->GetClass()->GetName());
    }
    if (Preset == nullptr)
    {
        UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: Neither the mission nor the game mode sets a Level Preset. Nothing will load."));
        return;
    }

    // A mission's fixed seed always builds the same level for that mission
    int32 Seed = 0;
    if (Mission != nullptr && Mission->FixedSeed != 0)
    {
        Seed = Mission->FixedSeed;
        SettingsSource += FString::Printf(TEXT(", fixed seed %d"), Seed);
    }

    // Replay builds the same map again
    const int32 ReplaySeed = GameInstance ? GameInstance->TakeReplaySeed() : 0;
    if (ReplaySeed != 0)
    {
        Seed = ReplaySeed;
        SettingsSource += FString::Printf(TEXT(", replaying seed %d"), ReplaySeed);
    }
    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Using %s."), *SettingsSource);

    // Area 0 is this mission. Each chained mission grows another area onto the map from its own preset.
    Areas.Reset();
    FGeneratedArea& FirstArea = Areas.AddDefaulted_GetRef();
    FirstArea.Mission = Mission;
    FirstArea.Settings = Preset->Settings;

    for (UMissionDefinition* Next = Mission ? Mission->GetChainedMission() : nullptr; Next != nullptr; Next = Next->GetChainedMission())
    {
        // Some rules need their area's own exit, so nothing can follow them
        const UMissionDefinition* Previous = Areas.Last().Mission;
        const TSubclassOf<ARavenGameMode> PreviousRules = Previous ? Previous->GameMode.LoadSynchronous() : nullptr;
        if (PreviousRules && PreviousRules->GetDefaultObject<ARavenGameMode>()->EndsChain())
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: %s must be the last mission of a chain. %s and anything after it are left off the map."), *Previous->GetName(), *Next->GetName());
            break;
        }

        // A chain that leads back to a mission already on the map would never end
        if (Areas.ContainsByPredicate([Next](const FGeneratedArea& Area) { return Area.Mission == Next; }))
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: The chain leads back to %s, which is already on the map. Stopping the chain there."), *Next->GetName());
            break;
        }
        if (Next->LevelPreset == nullptr)
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Chained mission %s has no Level Preset. Stopping the chain there."), *Next->GetName());
            break;
        }

        FGeneratedArea& Area = Areas.AddDefaulted_GetRef();
        Area.Mission = Next;
        Area.Settings = Next->LevelPreset->Settings;
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Chaining mission %s, preset %s, as area %d."), *Next->GetName(), *Next->LevelPreset->GetName(), Areas.Num());
    }

    if (!Map.Themes.IsEmpty())
    {
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Map themes %s replace every preset's."), *Map.Themes.ToStringSimple());
    }
    for (FGeneratedArea& Area : Areas)
    {
        // The map's themes replace every preset's when set
        if (!Map.Themes.IsEmpty())
        {
            Area.Settings.Themes = Map.Themes;
        }
        if (!FilterChunks(Area.Settings, Area.UsableChunks))
        {
            return;
        }
    }

    UsedSeed = Seed != 0 ? Seed : FMath::RandRange(1, MAX_int32 - 1);
    FRandomStream Stream(UsedSeed);

    if (GameInstance)
    {
        GameInstance->SetLastLevelSeed(UsedSeed);
    }

    // A layout is kept only if every cell gets a chunk and the chunks have enough markers for every area's spawn rules
    auto AllSpawnRulesFit = [this](const TArray<FPlacement>& Placements)
        {
            for (int32 Area = 0; Area < Areas.Num(); ++Area)
            {
                if (!SpawnRulesFit(Placements, Area))
                {
                    return false;
                }
            }
            return true;
        };

    TArray<FPlacement> Placements;
    bool bBuilt = false;
    for (int32 Attempt = 0; Attempt < Map.MaxAttempts && !bBuilt; ++Attempt)
    {
        bBuilt = BuildLayout(Stream) && PickChunks(Stream, Placements) && AllSpawnRulesFit(Placements);
    }

    if (!bBuilt)
    {
        UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: Seed %d gave no usable layout in %d tries. Either the catalog can't fill it, or the spawn rules need more markers than the chunks have. If chunk markers changed, press Refresh Marker Counts on the catalog."), UsedSeed, Map.MaxAttempts);
        return;
    }

    int32 ExitDistance = INDEX_NONE;
    int32 Farthest = 0;
    int32 Fillers = 0;
    int32 Borders = 0;
    for (const TPair<FIntPoint, FCell>& Pair : Cells)
    {
        Farthest = FMath::Max(Farthest, Pair.Value.DistanceFromStart);
        if (Pair.Value.Role == EChunkRole::Exit)
        {
            ExitDistance = Pair.Value.DistanceFromStart;
        }
        else if (Pair.Value.Role == EChunkRole::Filler)
        {
            ++Fillers;
        }
        else if (Pair.Value.Role == EChunkRole::Border || Pair.Value.Role == EChunkRole::BorderCorner)
        {
            ++Borders;
        }
    }
    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d cells (%d street, %d filler, %d border). Exit is %d steps from the start, the farthest cell %d."),
        Cells.Num(), Cells.Num() - Fillers - Borders, Fillers, Borders, ExitDistance, Farthest);

    // How varied the streets came out, to tune Repeat Penalty and Avoid Same Neighbour
    TMap<int32, int32> StreetUses;
    for (const FPlacement& Placement : Placements)
    {
        if (Cells.FindChecked(Placement.Cell).Role == EChunkRole::Normal)
        {
            ++StreetUses.FindOrAdd(Placement.Chunk);
        }
    }
    int32 MostUses = 0;
    for (const TPair<int32, int32>& Use : StreetUses)
    {
        MostUses = FMath::Max(MostUses, Use.Value);
    }
    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Streets use %d different chunks. The most repeated one appears %d times."), StreetUses.Num(), MostUses);

    for (const TPair<FIntPoint, FGameplayTag>& Pair : ObjectiveCells)
    {
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Objective %s at cell (%d, %d), %d steps from the start."),
            *Pair.Value.ToString(), Pair.Key.X, Pair.Key.Y, Cells.FindChecked(Pair.Key).DistanceFromStart);
    }

    // Before any chunk loads, so nothing can fall past it and every cell is covered by the navmesh
    FitKillVolume();
    FitNavBounds();

    FacePlayerAlongStart();
    PlaceGates();
    PickBlockedStreets(Stream);

    // Loads now, or one at a time in reveal mode. FinishLoading starts the navmesh wait when the last one is in.
    LoadChunks(Placements);
}

bool AProcLevelGenerator::FilterChunks(const FLevelGenSettings& For, TArray<int32>& OutUsable) const
{
    OutUsable.Reset();
    int32 Starts = 0;
    int32 Exits = 0;
    int32 Streets = 0;

    for (int32 Index = 0; Index < Map.Catalog->Chunks.Num(); ++Index)
    {
        const FLevelChunk& Chunk = Map.Catalog->Chunks[Index];

        // Switched off or missing its map
        if (Chunk.Weight <= 0.0f || Chunk.Level.IsNull())
        {
            continue;
        }

        // Any theme fits when the mission names none
        if (!For.Themes.IsEmpty() && !Chunk.ThemeTags.HasAny(For.Themes))
        {
            continue;
        }

        // A chunk with no Mission Tags fits every mission
        if (!Chunk.MissionTags.IsEmpty() && !Chunk.MissionTags.HasAny(For.MissionTags))
        {
            continue;
        }

        // An empty list means every layout
        if (Chunk.AllowedLayouts.Num() > 0 && !Chunk.AllowedLayouts.Contains(For.LayoutType))
        {
            continue;
        }

        OutUsable.Add(Index);
        if (Chunk.Role == EChunkRole::Start)
        {
            ++Starts;
        }
        else if (Chunk.Role == EChunkRole::Exit)
        {
            ++Exits;
        }
        else if (Chunk.Role == EChunkRole::Normal)
        {
            ++Streets;
        }
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d of %d chunks fit this mission (%d start, %d exit, %d street)."),
        OutUsable.Num(), Map.Catalog->Chunks.Num(), Starts, Exits, Streets);

    if (Starts == 0 || Exits == 0 || Streets == 0)
    {
        UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: Every level needs a Start, an Exit and Street chunks that fit the mission's tags, theme and layout. Nothing will load."));
        return false;
    }

    // Every objective the mission needs must have a chunk that provides it
    for (const FGameplayTag& Objective : For.RequiredObjectives)
    {
        const bool bProvided = OutUsable.ContainsByPredicate([&](int32 Index)
            {
                const FLevelChunk& Chunk = Map.Catalog->Chunks[Index];
                return Chunk.Role == EChunkRole::Objective && Chunk.ObjectiveTags.HasTag(Objective);
            });
        if (!bProvided)
        {
            UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: No Objective chunk provides %s for this mission. Check its Mission Tags and Theme. Nothing will load."), *Objective.ToString());
            return false;
        }
    }
    return true;
}

bool AProcLevelGenerator::BuildLayout(FRandomStream& Stream)
{
    // Area 0, from the first mission's settings
    if (!BuildStreets(Stream, Areas[0].Settings))
    {
        return false;
    }
    Areas[0].Centre = PlazaCentre;

    // Each chained area is built on its own from its mission's settings, then joined onto the exit of the area before it
    for (int32 Area = 1; Area < Areas.Num(); ++Area)
    {
        TMap<FIntPoint, FCell> Joined = MoveTemp(Cells);
        const bool bBuilt = BuildStreets(Stream, Areas[Area].Settings);

        TMap<FIntPoint, FCell> Built = MoveTemp(Cells);
        Cells = MoveTemp(Joined);
        if (!bBuilt || !JoinArea(Stream, Area, Built, PlazaCentre))
        {
            return false;
        }
    }

    if (Map.bAddFillerAndBorder)
    {
        AddFillerAndBorder();
    }

    // Last, so Interior and Edge rules can see the border. Each area gets its own mission's objectives.
    ObjectiveCells.Reset();
    for (int32 Area = 0; Area < Areas.Num(); ++Area)
    {
        if (!AssignObjectives(Stream, Area))
        {
            return false;
        }
    }
    return true;
}

bool AProcLevelGenerator::BuildStreets(FRandomStream& Stream, const FLevelGenSettings& For)
{
    Cells.Reset();
    PlazaCentre.Reset();

    bool bBuilt = false;
    switch (For.LayoutType)
    {
    case ELevelLayoutType::Grid:
        bBuilt = BuildGrid(Stream, For);
        break;

    case ELevelLayoutType::Plaza:
        bBuilt = BuildPlaza(Stream, For);
        break;

    case ELevelLayoutType::Linear:
    default:
        bBuilt = BuildLinear(Stream, For);
        break;
    }

    if (!bBuilt)
    {
        return false;
    }

    AddLoops(Stream, For);
    MeasureDistances();
    return true;
}

bool AProcLevelGenerator::JoinArea(FRandomStream& Stream, int32 Area, const TMap<FIntPoint, FCell>& Built, const TOptional<FIntPoint>& BuiltCentre)
{
    // The exit of the area before, where this one joins on
    FIntPoint ExitCell = FIntPoint::ZeroValue;
    bool bFoundExit = false;
    for (const TPair<FIntPoint, FCell>& Pair : Cells)
    {
        if (Pair.Value.Role == EChunkRole::Exit && Pair.Value.Area == Area - 1)
        {
            ExitCell = Pair.Key;
            bFoundExit = true;
            break;
        }
    }
    if (!bFoundExit)
    {
        return false;
    }

    // Every side of the exit with every turn of the new area, tried in an order set by the seed. X is the side, Y the turns.
    TArray<FIntPoint> Tries;
    for (int32 Side = 0; Side < 4; ++Side)
    {
        for (int32 Turns = 0; Turns < 4; ++Turns)
        {
            Tries.Add(FIntPoint(Side, Turns));
        }
    }
    for (int32 Index = Tries.Num() - 1; Index > 0; --Index)
    {
        Tries.Swap(Index, Stream.RandRange(0, Index));
    }

    // A quarter turn clockwise takes North (+X) to East (+Y), the same way RotateMask turns open sides
    auto Turn = [](FIntPoint Point, int32 Turns)
        {
            for (int32 Step = 0; Step < Turns; ++Step)
            {
                Point = FIntPoint(-Point.Y, Point.X);
            }
            return Point;
        };

    for (const FIntPoint& Try : Tries)
    {
        const FIntPoint Start = ExitCell + Directions[Try.X];

        // Every cell of the new area must land on an empty cell
        bool bFits = true;
        for (const TPair<FIntPoint, FCell>& Pair : Built)
        {
            if (Cells.Contains(Start + Turn(Pair.Key, Try.Y)))
            {
                bFits = false;
                break;
            }
        }
        if (!bFits)
        {
            continue;
        }

        for (const TPair<FIntPoint, FCell>& Pair : Built)
        {
            FCell Moved = Pair.Value;
            Moved.OpenMask = RotateMask(Moved.OpenMask, Try.Y);
            Moved.Area = static_cast<uint8>(Area);
            Cells.Add(Start + Turn(Pair.Key, Try.Y), Moved);
        }

        // The old exit and the new start become one street running from one area into the other
        Connect(ExitCell, Start);
        Cells.FindChecked(ExitCell).Role = EChunkRole::Normal;
        Cells.FindChecked(Start).Role = EChunkRole::Normal;

        FGeneratedArea& Joined = Areas[Area];
        Joined.StartCell = Start;
        Joined.JoinCell = ExitCell;
        Joined.Centre.Reset();
        if (BuiltCentre.IsSet())
        {
            Joined.Centre = Start + Turn(BuiltCentre.GetValue(), Try.Y);
        }

        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Area %d (%d cells) joined at (%d, %d) off area %d's exit (%d, %d), turned %d times."),
            Area + 1, Built.Num(), Start.X, Start.Y, Area, ExitCell.X, ExitCell.Y, Try.Y);
        return true;
    }

    UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Area %d doesn't fit anywhere next to area %d's exit. Trying another layout."), Area + 1, Area);
    return false;
}

bool AProcLevelGenerator::BuildLinear(FRandomStream& Stream, const FLevelGenSettings& For)
{
    const FIntPoint StartCell(0, 0);
    Cells.Add(StartCell);

    // Main path from start to exit
    TArray<FIntPoint> MainPath;
    if (!GrowPath(Stream, StartCell, For.MainPathLength - 1, MainPath))
    {
        return false;
    }
    Cells.FindChecked(StartCell).Role = EChunkRole::Start;
    Cells.FindChecked(MainPath.Last()).Role = EChunkRole::Exit;

    // Side streets off the middle of the main path, never the start or exit, so both stay dead ends
    const int32 LastMiddle = MainPath.Num() - 2;
    for (int32 Branch = 0; Branch < For.BranchCount && LastMiddle >= 0; ++Branch)
    {
        const FIntPoint Root = MainPath[Stream.RandRange(0, LastMiddle)];
        const int32 Length = Stream.RandRange(For.BranchLengthMin, FMath::Max(For.BranchLengthMin, For.BranchLengthMax));

        // A boxed-in branch just stops short
        TArray<FIntPoint> BranchCells;
        GrowPath(Stream, Root, Length, BranchCells);
    }

    return true;
}

bool AProcLevelGenerator::BuildGrid(FRandomStream& Stream, const FLevelGenSettings& For)
{
    const int32 Width = FMath::Max(2, For.GridWidth);
    const int32 Height = FMath::Max(2, For.GridHeight);
    const FIntPoint StartCell(0, 0);

    // Some cells are left out as closed blocks, which makes city blocks. The start is never left out.
    TSet<FIntPoint> Open;
    for (int32 X = 0; X < Width; ++X)
    {
        for (int32 Y = 0; Y < Height; ++Y)
        {
            const FIntPoint Cell(X, Y);
            if (Cell == StartCell || Stream.FRand() >= For.FillChance)
            {
                Open.Add(Cell);
            }
        }
    }

    // Carve the streets by wandering to an unvisited neighbour and backing up when stuck, so every street can be reached
    Cells.Add(StartCell);
    TArray<FIntPoint> Stack;
    Stack.Add(StartCell);
    while (Stack.Num() > 0)
    {
        const FIntPoint Current = Stack.Last();

        // The start keeps a single way out, to match the Start chunk
        const bool bStartDone = Current == StartCell && Cells.FindChecked(StartCell).OpenMask != 0;

        TArray<FIntPoint, TInlineAllocator<4>> Next;
        if (!bStartDone)
        {
            for (const FIntPoint& Dir : Directions)
            {
                const FIntPoint Cell = Current + Dir;
                if (Open.Contains(Cell) && !Cells.Contains(Cell))
                {
                    Next.Add(Cell);
                }
            }
        }

        if (Next.Num() == 0)
        {
            Stack.Pop();
            continue;
        }

        const FIntPoint Chosen = Next[Stream.RandRange(0, Next.Num() - 1)];
        Cells.Add(Chosen);
        Connect(Current, Chosen);
        Stack.Add(Chosen);
    }

    // Blocks walled off most of the grid. Try another layout.
    const int32 MinStreets = FMath::Max(2, FMath::CeilToInt(Width * Height * For.MinStreetShare));
    if (Cells.Num() < MinStreets)
    {
        return false;
    }

    // The exit is the dead end farthest from the start
    MeasureDistances();
    TArray<FIntPoint> Keys;
    Cells.GetKeys(Keys);
    SortCells(Keys);

    FIntPoint Exit = StartCell;
    int32 BestDistance = INDEX_NONE;
    for (const FIntPoint& Cell : Keys)
    {
        const FCell& Data = Cells.FindChecked(Cell);
        const bool bDeadEnd = FMath::CountBits(Data.OpenMask) == 1;
        if (Cell != StartCell && bDeadEnd && Data.DistanceFromStart > BestDistance)
        {
            BestDistance = Data.DistanceFromStart;
            Exit = Cell;
        }
    }
    if (BestDistance == INDEX_NONE)
    {
        return false;
    }

    Cells.FindChecked(StartCell).Role = EChunkRole::Start;
    Cells.FindChecked(Exit).Role = EChunkRole::Exit;
    return true;
}

bool AProcLevelGenerator::BuildPlaza(FRandomStream& Stream, const FLevelGenSettings& For)
{
    const int32 LaneMin = FMath::Max(1, For.LaneLengthMin);
    const int32 LaneMax = FMath::Max(LaneMin, For.LaneLengthMax);
    const FIntPoint StartCell(0, 0);

    // Lane cells side streets may grow from. Never the start, the centre or the exit.
    TArray<FIntPoint> LaneCells;

    // The start lane runs straight from the start to the centre, in a random direction
    const int32 StartDir = Stream.RandRange(0, 3);
    const int32 StartLength = Stream.RandRange(LaneMin, LaneMax);
    Cells.Add(StartCell);
    FIntPoint Previous = StartCell;
    for (int32 Step = 1; Step <= StartLength; ++Step)
    {
        const FIntPoint Next = StartCell + Directions[StartDir] * Step;
        Cells.Add(Next);
        Connect(Previous, Next);
        if (Step < StartLength)
        {
            LaneCells.Add(Next);
        }
        Previous = Next;
    }
    const FIntPoint Centre = Previous;
    PlazaCentre = Centre;

    // The other three lanes leave the centre on its other sides, then wander. The longest one ends at the exit.
    const int32 BackToStart = (StartDir + 2) % 4;
    FIntPoint Exit = StartCell;
    int32 ExitLength = 0;
    for (int32 Dir = 0; Dir < 4; ++Dir)
    {
        if (Dir == BackToStart)
        {
            continue;
        }

        // An earlier lane wandered into this one's first cell. Try another layout.
        const FIntPoint First = Centre + Directions[Dir];
        if (Cells.Contains(First))
        {
            return false;
        }
        Cells.Add(First);
        Connect(Centre, First);

        const int32 Length = Stream.RandRange(LaneMin, LaneMax);
        TArray<FIntPoint> Path;
        if (!GrowPath(Stream, First, Length - 1, Path))
        {
            return false;
        }

        const FIntPoint End = Path.Num() > 0 ? Path.Last() : First;
        LaneCells.Add(First);
        LaneCells.Append(Path);
        if (Length > ExitLength)
        {
            ExitLength = Length;
            Exit = End;
        }
    }
    LaneCells.Remove(Exit);

    Cells.FindChecked(StartCell).Role = EChunkRole::Start;
    Cells.FindChecked(Exit).Role = EChunkRole::Exit;

    // Side streets off the lanes. A boxed-in one just stops short.
    for (int32 Branch = 0; Branch < For.BranchCount && LaneCells.Num() > 0; ++Branch)
    {
        const FIntPoint Root = LaneCells[Stream.RandRange(0, LaneCells.Num() - 1)];
        const int32 Length = Stream.RandRange(For.BranchLengthMin, FMath::Max(For.BranchLengthMin, For.BranchLengthMax));
        TArray<FIntPoint> BranchCells;
        GrowPath(Stream, Root, Length, BranchCells);
    }

    return true;
}

void AProcLevelGenerator::AddLoops(FRandomStream& Stream, const FLevelGenSettings& For)
{
    // Join some neighbouring street cells that aren't joined yet, so there are loops
    if (For.LoopChance <= 0.0f)
    {
        return;
    }

    TArray<FIntPoint> Keys;
    Cells.GetKeys(Keys);
    SortCells(Keys);

    for (const FIntPoint& Cell : Keys)
    {
        // North and East only, so each pair is checked once
        for (int32 Dir = 0; Dir < 2; ++Dir)
        {
            const FIntPoint Other = Cell + Directions[Dir];
            const FCell* Mine = Cells.Find(Cell);
            const FCell* Theirs = Cells.Find(Other);

            if (Theirs == nullptr || (Mine->OpenMask & (1 << Dir)) != 0)
            {
                continue;
            }
            if (Mine->Role != EChunkRole::Normal || Theirs->Role != EChunkRole::Normal)
            {
                continue;
            }
            if (Stream.FRand() < For.LoopChance)
            {
                Connect(Cell, Other);
            }
        }
    }
}

void AProcLevelGenerator::MeasureDistances()
{
    // Walk outward from the start through open sides, one step at a time
    for (TPair<FIntPoint, FCell>& Pair : Cells)
    {
        Pair.Value.DistanceFromStart = INDEX_NONE;
    }

    const FIntPoint StartCell(0, 0);
    FCell* Start = Cells.Find(StartCell);
    if (Start == nullptr)
    {
        return;
    }
    Start->DistanceFromStart = 0;

    TArray<FIntPoint> Queue;
    Queue.Add(StartCell);
    for (int32 Head = 0; Head < Queue.Num(); ++Head)
    {
        const FIntPoint Current = Queue[Head];
        const FCell& CurrentCell = Cells.FindChecked(Current);

        for (int32 Dir = 0; Dir < 4; ++Dir)
        {
            if ((CurrentCell.OpenMask & (1 << Dir)) == 0)
            {
                continue;
            }
            FCell* Neighbour = Cells.Find(Current + Directions[Dir]);
            if (Neighbour && Neighbour->DistanceFromStart == INDEX_NONE)
            {
                Neighbour->DistanceFromStart = CurrentCell.DistanceFromStart + 1;
                Queue.Add(Current + Directions[Dir]);
            }
        }
    }
}

void AProcLevelGenerator::AddFillerAndBorder()
{
    // Only add what every area has chunks for, so a missing set is skipped instead of failing the level
    auto HasRole = [this](EChunkRole WantedRole)
        {
            for (const FGeneratedArea& Area : Areas)
            {
                if (!Area.UsableChunks.ContainsByPredicate([&](int32 Index) { return Map.Catalog->Chunks[Index].Role == WantedRole; }))
                {
                    return false;
                }
            }
            return true;
        };
    const bool bHasFiller = HasRole(EChunkRole::Filler);
    const bool bHasBorder = HasRole(EChunkRole::Border);
    const bool bHasCorner = HasRole(EChunkRole::BorderCorner);

    // Each filler and border cell belongs to the area of the nearest street cell
    TArray<TPair<FIntPoint, uint8>> Streets;
    for (const TPair<FIntPoint, FCell>& Pair : Cells)
    {
        Streets.Add({ Pair.Key, Pair.Value.Area });
    }
    auto NearestArea = [&Streets](const FIntPoint& Key)
        {
            uint8 Area = 0;
            int32 Best = MAX_int32;
            for (const TPair<FIntPoint, uint8>& Street : Streets)
            {
                const int32 Steps = FMath::Abs(Street.Key.X - Key.X) + FMath::Abs(Street.Key.Y - Key.Y);
                if (Steps < Best)
                {
                    Best = Steps;
                    Area = Street.Value;
                }
            }
            return Area;
        };

    // The rectangle around every street cell
    FIntPoint Min(MAX_int32, MAX_int32);
    FIntPoint Max(MIN_int32, MIN_int32);
    for (const TPair<FIntPoint, FCell>& Pair : Cells)
    {
        Min.X = FMath::Min(Min.X, Pair.Key.X);
        Min.Y = FMath::Min(Min.Y, Pair.Key.Y);
        Max.X = FMath::Max(Max.X, Pair.Key.X);
        Max.Y = FMath::Max(Max.Y, Pair.Key.Y);
    }

    // Empty cells inside the rectangle become closed blocks
    if (bHasFiller)
    {
        for (int32 X = Min.X; X <= Max.X; ++X)
        {
            for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
            {
                const FIntPoint Cell(X, Y);
                if (!Cells.Contains(Cell))
                {
                    FCell& Filler = Cells.Add(Cell);
                    Filler.Role = EChunkRole::Filler;
                    Filler.Area = NearestArea(Cell);
                }
            }
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No Filler chunk fits this mission. Empty cells stay empty."));
    }

    // A ring one cell outside the rectangle. On a border cell, Open marks the side facing the map.
    if (bHasBorder && bHasCorner)
    {
        for (int32 X = Min.X - 1; X <= Max.X + 1; ++X)
        {
            for (int32 Y = Min.Y - 1; Y <= Max.Y + 1; ++Y)
            {
                const bool bOutsideX = X < Min.X || X > Max.X;
                const bool bOutsideY = Y < Min.Y || Y > Max.Y;
                if (!bOutsideX && !bOutsideY)
                {
                    continue;
                }

                uint8 FacingMap = 0;

                // the map is to the North
                if (X < Min.X) { FacingMap |= 1; }

                // the map is to the East
                if (Y < Min.Y) { FacingMap |= 2; }

                // the map is to the South
                if (X > Max.X) { FacingMap |= 4; }

                // the map is to the West
                if (Y > Max.Y) { FacingMap |= 8; }

                FCell& Border = Cells.Add(FIntPoint(X, Y));
                Border.Role = (bOutsideX && bOutsideY) ? EChunkRole::BorderCorner : EChunkRole::Border;
                Border.OpenMask = FacingMap;
                Border.Area = NearestArea(FIntPoint(X, Y));
            }
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No Border and Border Corner chunks fit this mission. No outer ring."));
    }
}

bool AProcLevelGenerator::AssignObjectives(FRandomStream& Stream, int32 Area)
{
    const FGameplayTagContainer& Objectives = Areas[Area].Settings.RequiredObjectives;
    const TOptional<FIntPoint>& Centre = Areas[Area].Centre;
    if (Objectives.IsEmpty())
    {
        return true;
    }

    TArray<FIntPoint> Keys;
    Cells.GetKeys(Keys);
    SortCells(Keys);

    TArray<int32> NoUses;
    NoUses.Init(0, Map.Catalog->Chunks.Num());
    TArray<int32, TInlineAllocator<4>> Fits;

    for (const FGameplayTag& Objective : Objectives)
    {
        // Street cells where a chunk providing this objective fits its open sides and placement rules
        TArray<FIntPoint> Spots;
        for (const FIntPoint& Key : Keys)
        {
            const FCell& Cell = Cells.FindChecked(Key);
            if (Cell.Role != EChunkRole::Normal || Cell.Area != Area)
            {
                continue;
            }

            // The cells where the areas meet stay streets, for the gates
            if (IsJoinCell(Key))
            {
                continue;
            }

            FCell AsObjective = Cell;
            AsObjective.Role = EChunkRole::Objective;
            for (const int32 Index : Areas[Cell.Area].UsableChunks)
            {
                const FLevelChunk& Chunk = Map.Catalog->Chunks[Index];
                if (!Chunk.ObjectiveTags.HasTag(Objective) || !ChunkAllowedAt(Index, Key, AsObjective, NoUses))
                {
                    continue;
                }

                FitTurns(Chunk, Cell.OpenMask, Fits);
                if (Fits.Num() > 0)
                {
                    Spots.Add(Key);
                    break;
                }
            }
        }

        if (Spots.Num() == 0)
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No cell fits objective %s. Trying another layout."), *Objective.ToString());
            return false;
        }

        // A Plaza area's centre is the objective's home when it fits
        const FIntPoint Chosen = (Centre.IsSet() && Spots.Contains(Centre.GetValue()))
            ? Centre.GetValue()
            : Spots[Stream.RandRange(0, Spots.Num() - 1)];

        Cells.FindChecked(Chosen).Role = EChunkRole::Objective;
        ObjectiveCells.Add(Chosen, Objective);
    }

    return true;
}

bool AProcLevelGenerator::IsJoinCell(const FIntPoint& Key) const
{
    // Area 0 joins onto nothing, so its start isn't one
    for (int32 Area = 1; Area < Areas.Num(); ++Area)
    {
        if (Key == Areas[Area].StartCell || Key == Areas[Area].JoinCell)
        {
            return true;
        }
    }
    return false;
}

bool AProcLevelGenerator::GrowPath(FRandomStream& Stream, FIntPoint From, int32 Steps, TArray<FIntPoint>& OutPath)
{
    OutPath.Reset();
    FIntPoint Current = From;

    for (int32 Step = 0; Step < Steps; ++Step)
    {
        // Neighbours nothing has used yet
        TArray<FIntPoint, TInlineAllocator<4>> Free;
        for (const FIntPoint& Dir : Directions)
        {
            if (!Cells.Contains(Current + Dir))
            {
                Free.Add(Current + Dir);
            }
        }

        if (Free.Num() == 0)
        {
            return false;
        }

        const FIntPoint Next = Free[Stream.RandRange(0, Free.Num() - 1)];
        Cells.Add(Next);
        Connect(Current, Next);
        OutPath.Add(Next);
        Current = Next;
    }

    return true;
}

void AProcLevelGenerator::Connect(const FIntPoint& A, const FIntPoint& B)
{
    for (int32 Dir = 0; Dir < 4; ++Dir)
    {
        if (B - A == Directions[Dir])
        {
            Cells.FindChecked(A).OpenMask |= 1 << Dir;
            Cells.FindChecked(B).OpenMask |= 1 << ((Dir + 2) % 4);
            return;
        }
    }
}

    bool AProcLevelGenerator::PickChunks(FRandomStream& Stream, TArray<FPlacement>& OutPlacements) const
    {
        OutPlacements.Reset();

        TArray<FIntPoint> Keys;
        Cells.GetKeys(Keys);
        SortCells(Keys);

        // How often each catalog chunk is used so far, and which chunk each cell got
        TArray<int32> UseCounts;
        UseCounts.Init(0, Map.Catalog->Chunks.Num());
        TMap<FIntPoint, int32> CellChunks;

        auto Place = [&](const FIntPoint& Key, int32 Chunk, int32 Turns)
            {
                FPlacement Placement;
                Placement.Cell = Key;
                Placement.Chunk = Chunk;
                Placement.Turns = Turns;
                OutPlacements.Add(Placement);
                CellChunks.Add(Key, Chunk);
                ++UseCounts[Chunk];
            };

        // Chunks with a Min Count go first, each into a random cell it fits
        TArray<int32, TInlineAllocator<4>> Fits;

        // In catalog order, so the same seed always places them the same way
        for (int32 Index = 0; Index < Map.Catalog->Chunks.Num(); ++Index)
        {
            // Skip chunks no area can use. ChunkAllowedAt keeps each one inside the areas that can.
            if (!Areas.ContainsByPredicate([Index](const FGeneratedArea& Area) { return Area.UsableChunks.Contains(Index); }))
            {
                continue;
            }

            const FLevelChunk& Chunk = Map.Catalog->Chunks[Index];
            for (int32 Placed = 0; Placed < Chunk.MinCount; ++Placed)
            {
                TArray<TPair<FIntPoint, int32>> Spots;
                for (const FIntPoint& Key : Keys)
                {
                    const FCell& Cell = Cells.FindChecked(Key);
                    if (CellChunks.Contains(Key) || !ChunkAllowedAt(Index, Key, Cell, UseCounts))
                    {
                        continue;
                    }

                    FitTurns(Chunk, Cell.OpenMask, Fits);
                    for (const int32 Turns : Fits)
                    {
                        Spots.Add({ Key, Turns });
                    }
                }

                if (Spots.Num() == 0)
                {
                    UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: %s needs %d in the level but only %d fit. Trying another layout."),
                        *Chunk.Level.GetAssetName(), Chunk.MinCount, Placed);
                    return false;
                }

                const TPair<FIntPoint, int32>& Spot = Spots[Stream.RandRange(0, Spots.Num() - 1)];
                Place(Spot.Key, Index, Spot.Value);
            }
        }

        // Every other cell
        for (const FIntPoint& Key : Keys)
        {
            if (CellChunks.Contains(Key))
            {
                continue;
            }

            const FCell& Cell = Cells.FindChecked(Key);
            int32 Chunk = INDEX_NONE;
            int32 Turns = 0;
            if (!PickChunk(Key, Cell, Stream, UseCounts, CellChunks, Chunk, Turns))
            {
                UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No %s chunk fits open sides N%d E%d S%d W%d. Trying another layout."),
                    *UEnum::GetValueAsString(Cell.Role),
                    (Cell.OpenMask & 1) ? 1 : 0, (Cell.OpenMask & 2) ? 1 : 0, (Cell.OpenMask & 4) ? 1 : 0, (Cell.OpenMask & 8) ? 1 : 0);
                return false;
            }
            Place(Key, Chunk, Turns);
        }

        return true;
    }

    bool AProcLevelGenerator::PickChunk(const FIntPoint& Key, const FCell& Cell, FRandomStream& Stream, const TArray<int32>& UseCounts, const TMap<FIntPoint, int32>& CellChunks, int32& OutChunk, int32& OutTurns) const
    {
        struct FOption
        {
            int32 Chunk;
            int32 Turns;
            float Weight;
            bool bSameAsNeighbour;
        };

        // Chunks already placed next to this cell
        TArray<int32, TInlineAllocator<4>> NeighbourChunks;
        for (const FIntPoint& Dir : Directions)
        {
            if (const int32* Found = CellChunks.Find(Key + Dir))
            {
                NeighbourChunks.Add(*Found);
            }
        }

        // Each cell picks from its own area's chunks, weighted by its own area's settings
        const FGeneratedArea& Area = Areas[Cell.Area];

        TArray<FOption> Options;
        TArray<int32, TInlineAllocator<4>> Fits;
        for (const int32 Index : Area.UsableChunks)
        {
            if (!ChunkAllowedAt(Index, Key, Cell, UseCounts))
            {
                continue;
            }

            const FLevelChunk& Chunk = Map.Catalog->Chunks[Index];
            FitTurns(Chunk, Cell.OpenMask, Fits);

            // Split the weight so a symmetric chunk isn't picked more just because more turns fit.
            // Each earlier use in this level multiplies it by the Repeat Penalty.
            const float Repeat = FMath::Pow(Area.Settings.RepeatPenalty, static_cast<float>(UseCounts[Index]));
            for (const int32 Turns : Fits)
            {
                Options.Add({ Index, Turns, Chunk.Weight / Fits.Num() * Repeat, NeighbourChunks.Contains(Index) });
            }
        }

        if (Options.Num() == 0)
        {
            return false;
        }

        // Drop chunks that match a neighbour, unless nothing else fits
        if (Area.Settings.bAvoidSameNeighbour && Options.ContainsByPredicate([](const FOption& Option) { return !Option.bSameAsNeighbour; }))
        {
            Options.RemoveAll([](const FOption& Option) { return Option.bSameAsNeighbour; });
        }

        float TotalWeight = 0.0f;
        for (const FOption& Option : Options)
        {
            TotalWeight += Option.Weight;
        }

        // A Repeat Penalty of 0 can zero every weight. Pick evenly so the cell still gets a chunk.
        if (TotalWeight <= KINDA_SMALL_NUMBER)
        {
            const FOption& Option = Options[Stream.RandRange(0, Options.Num() - 1)];
            OutChunk = Option.Chunk;
            OutTurns = Option.Turns;
            return true;
        }

        float Roll = Stream.FRandRange(0.0f, TotalWeight);
        for (const FOption& Option : Options)
        {
            Roll -= Option.Weight;
            if (Roll <= 0.0f)
            {
                OutChunk = Option.Chunk;
                OutTurns = Option.Turns;
                return true;
            }
        }

        OutChunk = Options.Last().Chunk;
        OutTurns = Options.Last().Turns;
        return true;
    }

    bool AProcLevelGenerator::ChunkAllowedAt(int32 ChunkIndex, const FIntPoint& Key, const FCell& Cell, const TArray<int32>& UseCounts) const
    {
        const FLevelChunk& Chunk = Map.Catalog->Chunks[ChunkIndex];

        if (Chunk.Role != Cell.Role)
        {
            return false;
        }

        // Only chunks that fit this cell's area's mission tags, theme and layout
        if (!Areas[Cell.Area].UsableChunks.Contains(ChunkIndex))
        {
            return false;
        }

        // An objective cell takes only a chunk that provides its objective
        if (Cell.Role == EChunkRole::Objective)
        {
            const FGameplayTag* Objective = ObjectiveCells.Find(Key);
            if (Objective && !Chunk.ObjectiveTags.HasTag(*Objective))
            {
                return false;
            }
        }

        if (Chunk.MaxCount > 0 && UseCounts[ChunkIndex] >= Chunk.MaxCount)
        {
            return false;
        }

        if (CellsFromStart(Key, Cell.DistanceFromStart, AreaStartCell(Cell.Area)) < Chunk.MinCellsFromStart)
        {
            return false;
        }

        if (Chunk.Placement != EChunkPlacement::Anywhere)
        {
            const bool bEdge = IsEdgeCell(Key);
            const bool bWantsEdge = Chunk.Placement == EChunkPlacement::Edge;
            if (bEdge != bWantsEdge)
            {
                return false;
            }
        }

        return true;
    }

    bool AProcLevelGenerator::IsEdgeCell(const FIntPoint& Key) const
    {
        // On the edge if any side touches the border, or touches nothing at all
        for (const FIntPoint& Dir : Directions)
        {
            const FCell* Neighbour = Cells.Find(Key + Dir);
            if (Neighbour == nullptr || Neighbour->Role == EChunkRole::Border || Neighbour->Role == EChunkRole::BorderCorner)
            {
                return true;
            }
        }
        return false;
    }

    void AProcLevelGenerator::LoadChunks(const TArray<FPlacement>& Placements)
    {
    CellLevels.Reset();
    CellTurns.Reset();

        // Load them all now so the player has ground under them straight away
    if (Map.RevealStepTime <= 0.0f)
    {
        // The start chunk goes in first, on its own
        for (const FPlacement& Placement : Placements)
        {
            if (Cells.FindChecked(Placement.Cell).Role == EChunkRole::Start)
            {
                LoadChunk(Placement);
                UGameplayStatics::FlushLevelStreaming(this);
            }
        }
        for (const FPlacement& Placement : Placements)
        {
            if (Cells.FindChecked(Placement.Cell).Role != EChunkRole::Start)
            {
                LoadChunk(Placement);
            }
        }
        UGameplayStatics::FlushLevelStreaming(this);
        FinishLoading();
        return;
    }

    // Each area's streets spread out from its start in play order, then the filler blocks, then the border closes in
    const int32 FillerGroup = Areas.Num();
    auto RevealKey = [this, FillerGroup](const FPlacement& Placement)
        {
            const FCell& Cell = Cells.FindChecked(Placement.Cell);

            // The player stands on the start chunk, so it goes before everything else
            if (Cell.Role == EChunkRole::Start)
            {
                return FIntPoint(-1, 0);
            }

            const bool bBorder = Cell.Role == EChunkRole::Border || Cell.Role == EChunkRole::BorderCorner;
            const int32 Group = bBorder ? FillerGroup + 1 : (Cell.Role == EChunkRole::Filler ? FillerGroup : Cell.Area);
            const int32 Distance = Group < FillerGroup ? Cell.DistanceFromStart : FMath::Abs(Placement.Cell.X) + FMath::Abs(Placement.Cell.Y);
            return FIntPoint(Group, Distance);
        };

    PendingPlacements = Placements;
    PendingPlacements.StableSort([&RevealKey](const FPlacement& A, const FPlacement& B)
        {
            const FIntPoint KeyA = RevealKey(A);
            const FIntPoint KeyB = RevealKey(B);
            return KeyA.X < KeyB.X || (KeyA.X == KeyB.X && KeyA.Y < KeyB.Y);
        });
    NextReveal = 0;

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Revealing %d chunks, one every %.2fs after %.1fs."),
        PendingPlacements.Num(), Map.RevealStepTime, Map.RevealStartDelay);

    // The timer is set first so the first call can clear it if that was the only chunk
    GetWorldTimerManager().SetTimer(RevealTimer, this, &AProcLevelGenerator::RevealNextChunk, Map.RevealStepTime, true, Map.RevealStartDelay);

    // The start chunk loads now so the player has ground under them
    RevealNextChunk();
}

void AProcLevelGenerator::LoadChunk(const FPlacement& Placement)
{
    const FLevelChunk& Chunk = Map.Catalog->Chunks[Placement.Chunk];
    const float CellSize = Map.Catalog->CellSize;
    const FVector Location = GetActorLocation() + FVector(Placement.Cell.X * CellSize, Placement.Cell.Y * CellSize, 0.0f);
    const FRotator Rotation(0.0f, Placement.Turns * 90.0f, 0.0f);

    bool bLoaded = false;
    ULevelStreamingDynamic* Streaming = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, Chunk.Level, Location, Rotation, bLoaded);
    if (bLoaded && Streaming)
    {
        // Loaded in full during the flush, so the ground is there before the player can fall
        if (Cells.FindChecked(Placement.Cell).Role == EChunkRole::Start)
        {
            Streaming->bShouldBlockOnLoad = true;
        }

        LoadedChunks.Add(Streaming);
        CellLevels.Add(Placement.Cell, Streaming);
        CellTurns.Add(Placement.Cell, Placement.Turns);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Could not load %s."), *Chunk.Level.ToString());
    }
}

void AProcLevelGenerator::RevealNextChunk()
{
    if (PendingPlacements.IsValidIndex(NextReveal))
    {
        LoadChunk(PendingPlacements[NextReveal]);
        ++NextReveal;

        // Show this one now instead of a few frames later
        UGameplayStatics::FlushLevelStreaming(this);
    }

    if (NextReveal >= PendingPlacements.Num())
    {
        GetWorldTimerManager().ClearTimer(RevealTimer);
        PendingPlacements.Reset();
        NextReveal = 0;
        FinishLoading();
    }
}

void AProcLevelGenerator::FinishLoading()
{
    // A cold load can still be adding chunks to the world after the flush. Their markers don't exist until they're visible.
    int32 NotVisible = 0;
    for (const ULevelStreamingDynamic* Streaming : LoadedChunks)
    {
        if (Streaming && !Streaming->IsLevelVisible())
        {
            ++NotVisible;
        }
    }

    const float Now = GetWorld()->GetTimeSeconds();
    if (ChunkWaitStart < 0.0f)
    {
        ChunkWaitStart = Now;
    }

    if (NotVisible > 0)
    {
        if (Now - ChunkWaitStart < Map.MaxNavWait)
        {
            UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Waiting for %d of %d chunks to become visible."), NotVisible, LoadedChunks.Num());
            GetWorldTimerManager().SetTimer(NavTimer, this, &AProcLevelGenerator::FinishLoading, Map.NavCheckInterval, false);
            return;
        }

        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: %d chunks still not visible after %.1fs. Placing spawns anyway."), NotVisible, Now - ChunkWaitStart);
    }

    // A chunk that turned visible this check may not answer traces yet, so everything gets one more check before the edges are tested
    if (!bChunksSettled)
    {
        bChunksSettled = true;
        GetWorldTimerManager().SetTimer(NavTimer, this, &AProcLevelGenerator::FinishLoading, Map.NavCheckInterval, false);
        return;
    }
    bChunksSettled = false;
    ChunkWaitStart = -1.0f;

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Seed %d, %d chunks loaded."), UsedSeed, LoadedChunks.Num());

    // Every chunk's side stubs exist now. The navmesh wait below builds around the blocked streets.
    PlaceBlockedStreets();

    // With every neighbour in, walls on a chunk's edge can tell whether they face open ground
    ShowEdgeFronts();

    // Sidewalks that meet across a chunk edge with their fronts out of line get a slab joining them
    JoinWalkEnds();

    // The disaster's damage goes on once every front that will show is showing
    ApplyDamage();

    // Each theme's wrecks, rubble and bodies go down before the mission's actors, and the navmesh below builds round them
    ScatterChunks();

    // Walls go up before the spawn rules, so nothing they need is placed behind one
    PlaceBarriers();

    // Every chunk's markers exist now. Place the mission's actors before the mission counts them.
    // Later areas wait for SpawnArea, when their mission starts.
    SpawnArea(0);

    NavWaitStart = GetWorld()->GetTimeSeconds();
    GetWorldTimerManager().SetTimer(NavTimer, this, &AProcLevelGenerator::CheckNavigation, Map.NavCheckInterval, true);
}

TArray<AActor*> AProcLevelGenerator::SpawnArea(int32 Area)
{
    TArray<AActor*> Placed;
    if (!Areas.IsValidIndex(Area) || Areas[Area].bSpawned)
    {
        return Placed;
    }
    Areas[Area].bSpawned = true;

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Spawning area %d."), Area + 1);
    const int32 First = SpawnedActors.Num();
    ApplySpawnRules(Area);
    FillDoorRooms(Area);

    // Everything this area's rules just added
    for (int32 Index = First; Index < SpawnedActors.Num(); ++Index)
    {
        Placed.Add(SpawnedActors[Index]);
    }
    return Placed;
}

int32 AProcLevelGenerator::GetAreaAt(const FVector& Location) const
{
    if (Map.Catalog == nullptr)
    {
        return INDEX_NONE;
    }

    const float CellSize = Map.Catalog->CellSize;
    const FVector Local = Location - GetActorLocation();
    const FCell* Cell = Cells.Find(FIntPoint(FMath::RoundToInt(Local.X / CellSize), FMath::RoundToInt(Local.Y / CellSize)));
    return Cell ? Cell->Area : INDEX_NONE;
}

FVector AProcLevelGenerator::GetAreaStartLocation(int32 Area) const
{
    if (Map.Catalog == nullptr)
    {
        return GetActorLocation();
    }

    const float CellSize = Map.Catalog->CellSize;
    const FIntPoint Start = AreaStartCell(Area);
    return GetActorLocation() + FVector(Start.X * CellSize, Start.Y * CellSize, 0.0f);
}

bool AProcLevelGenerator::SpawnRulesFit(const TArray<FPlacement>& Placements, int32 Area) const
{
    const TArray<FMissionSpawnRule>& Rules = Areas[Area].Settings.SpawnRules;
    if (Rules.Num() == 0)
    {
        return true;
    }

    // Markers each of this area's cells has left, from the catalog's counts for the chunk placed there
    TMap<FIntPoint, TMap<FGameplayTag, int32>> Left;
    for (const FPlacement& Placement : Placements)
    {
        if (Cells.FindChecked(Placement.Cell).Area == Area)
        {
            Left.Add(Placement.Cell, Map.Catalog->Chunks[Placement.Chunk].MarkerCounts);
        }
    }

    // Same filters as ApplySpawnRules. Each rule holds back its Count Min so later rules can't count those markers.
    for (const FMissionSpawnRule& Rule : Rules)
    {
        if (!Rule.ActorClass || !Rule.MarkerTag.IsValid() || Rule.CountMin <= 0)
        {
            continue;
        }

        int32 Needed = Rule.CountMin;
        for (TPair<FIntPoint, TMap<FGameplayTag, int32>>& Pair : Left)
        {
            if (Needed == 0)
            {
                break;
            }

            const FCell& Cell = Cells.FindChecked(Pair.Key);
            const int32 Distance = CellsFromStart(Pair.Key, Cell.DistanceFromStart, AreaStartCell(Area));
            if (Distance < Rule.MinCellsFromStart || (Rule.MaxCellsFromStart > 0 && Distance > Rule.MaxCellsFromStart))
            {
                continue;
            }

            int32 CellRoom = Rule.MaxPerCell > 0 ? Rule.MaxPerCell : MAX_int32;
            for (TPair<FGameplayTag, int32>& Count : Pair.Value)
            {
                if (Needed == 0 || CellRoom == 0)
                {
                    break;
                }

                // A marker counts if its tag is the rule's tag or one under it, like FindMarkers
                if (!Count.Key.MatchesTag(Rule.MarkerTag))
                {
                    continue;
                }

                const int32 Take = FMath::Min3(Count.Value, CellRoom, Needed);
                Count.Value -= Take;
                CellRoom -= Take;
                Needed -= Take;
            }
        }

        if (Needed > 0)
        {
            UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Layout thrown out. Area %d spawn rule %s needs %d on %s, only %d fit."),
                Area + 1, *Rule.ActorClass->GetName(), Rule.CountMin, *Rule.MarkerTag.ToString(), Rule.CountMin - Needed);
            return false;
        }
    }

    return true;
}

void AProcLevelGenerator::ApplySpawnRules(int32 Area)
{
    const TArray<FMissionSpawnRule>& Rules = Areas[Area].Settings.SpawnRules;
    if (Rules.Num() == 0)
    {
        return;
    }

    // Its own stream per area, so the same seed gives the same spawns however many layouts were tried
    FRandomStream Stream(UsedSeed + 1 + Area);
    const FVector Origin = GetActorLocation();
    const float CellSize = Map.Catalog->CellSize;

    // A marker one rule used is never used again, and none behind a barrier's wall is used at all
    TSet<const AMissionMarker*> UsedMarkers = SealedMarkers;

    for (const FMissionSpawnRule& Rule : Rules)
    {
        if (!Rule.ActorClass || !Rule.MarkerTag.IsValid())
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: A spawn rule has no Actor Class or Marker Tag. Skipped."));
            continue;
        }

        // Markers with this tag, within the rule's distance from the start, not already used
        TArray<AMissionMarker*> Markers;
        AMissionMarker::FindMarkers(this, Rule.MarkerTag, Markers);

        TArray<TPair<AMissionMarker*, FIntPoint>> Spots;
        for (AMissionMarker* Marker : Markers)
        {
            if (UsedMarkers.Contains(Marker))
            {
                continue;
            }

            const FVector Local = Marker->GetActorLocation() - Origin;
            const FIntPoint Key(FMath::RoundToInt(Local.X / CellSize), FMath::RoundToInt(Local.Y / CellSize));
            // Only markers in this area's cells
            const FCell* Cell = Cells.Find(Key);
            if (Cell == nullptr || Cell->Area != Area)
            {
                continue;
            }

            const int32 Distance = CellsFromStart(Key, Cell->DistanceFromStart, AreaStartCell(Area));
            if (Distance < Rule.MinCellsFromStart || (Rule.MaxCellsFromStart > 0 && Distance > Rule.MaxCellsFromStart))
            {
                continue;
            }
            Spots.Add({ Marker, Key });
        }

        // Shuffle with the seed
        for (int32 Index = Spots.Num() - 1; Index > 0; --Index)
        {
            Spots.Swap(Index, Stream.RandRange(0, Index));
        }

        // Characters stand on the marker instead of starting halfway into the floor
        float Lift = Rule.HeightOffset;
        if (const ACharacter* Character = Cast<ACharacter>(Rule.ActorClass->GetDefaultObject()))
        {
            Lift += Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        }

        const int32 Wanted = Stream.RandRange(Rule.CountMin, FMath::Max(Rule.CountMin, Rule.CountMax));
        TMap<FIntPoint, int32> PerCell;
        int32 Placed = 0;

        const auto SpawnOne = [&](const FVector& Location, float Yaw) -> AActor*
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
            AActor* Spawned = GetWorld()->SpawnActor<AActor>(Rule.ActorClass, Location, FRotator(0.0f, Yaw, 0.0f), Params);

            // AI placed by code doesn't get its controller unless asked
            APawn* Pawn = Cast<APawn>(Spawned);
            if (Pawn && Pawn->GetController() == nullptr)
            {
                Pawn->SpawnDefaultController();
            }
            if (Spawned)
            {
                SpawnedActors.Add(Spawned);
            }
            return Spawned;
        };

        // Door rooms go first, each on its own roll. The door in front is the guard, so none are added.
        int32 InRooms = 0;
        for (FDoorRoom& Room : DoorRooms)
        {
            if (Placed >= Wanted || Rule.DoorRoomChance <= 0.0f)
            {
                break;
            }
            if (!Room.bFilled && Room.Area == Area && Stream.FRand() < Rule.DoorRoomChance && SpawnOne(Room.Room + FVector(0.0f, 0.0f, Lift), Room.Yaw))
            {
                Room.bFilled = true;
                ++Placed;
                ++InRooms;
            }
        }

        for (const TPair<AMissionMarker*, FIntPoint>& Spot : Spots)
        {
            if (Placed >= Wanted)
            {
                break;
            }

            int32& InCell = PerCell.FindOrAdd(Spot.Value);
            if (Rule.MaxPerCell > 0 && InCell >= Rule.MaxPerCell)
            {
                continue;
            }

            const FVector Location = Spot.Key->GetActorLocation() + FVector(0.0f, 0.0f, Lift);
            const float Yaw = Rule.bRandomYaw ? Stream.FRandRange(0.0f, 360.0f) : Spot.Key->GetActorRotation().Yaw;
            AActor* Spawned = SpawnOne(Location, Yaw);
            if (Spawned == nullptr)
            {
                continue;
            }
            UsedMarkers.Add(Spot.Key);
            ++InCell;
            ++Placed;

            PlaceGuards(Rule, Spawned, Area, Stream);
        }

        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Area %d spawn rule %s on %s placed %d (wanted %d, %d markers in range), %d behind doors."),
            Area + 1, *Rule.ActorClass->GetName(), *Rule.MarkerTag.ToString(), Placed, Wanted, Spots.Num(), InRooms);

        if (Placed < Rule.CountMin)
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Spawn rule %s placed %d, fewer than its Count Min %d. Not enough %s markers in range."),
                *Rule.ActorClass->GetName(), Placed, Rule.CountMin, *Rule.MarkerTag.ToString());
        }
    }
}

void AProcLevelGenerator::PlaceBarriers()
{
    UWorld* World = GetWorld();

    // Every marker, whatever its tag, since anything behind a wall is switched off
    TArray<const AMissionMarker*> Markers;
    for (TActorIterator<AMissionMarker> It(World); It; ++It)
    {
        Markers.Add(*It);
    }

    int32 Walled = 0;
    int32 Total = 0;
    for (TActorIterator<AChunkBarrier> It(World); It; ++It)
    {
        AChunkBarrier* Barrier = *It;
        const int32 Area = GetAreaAt(Barrier->GetActorLocation());
        if (!Areas.IsValidIndex(Area) || !Barrier->WallClass)
        {
            continue;
        }
        ++Total;

        // Its own roll from the seed and where it stands, so the same seed walls off the same alleys
        const FLevelGenSettings& Settings = Areas[Area].Settings;
        FRandomStream Stream(HashCombine(GetTypeHash(UsedSeed), GetTypeHash(Barrier->GetActorLocation())));
        if (Stream.FRand() >= Settings.BarrierChance)
        {
            continue;
        }

        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        AActor* Wall = World->SpawnActor<AActor>(Barrier->WallClass, Barrier->GetActorTransform(), Params);
        if (Wall == nullptr)
        {
            continue;
        }
        SpawnedActors.Add(Wall);
        ++Walled;

        for (const AMissionMarker* Marker : Markers)
        {
            if (Barrier->Seals(Marker->GetActorLocation()))
            {
                SealedMarkers.Add(Marker);
            }
        }

        // Weighted pick of what waits behind it
        float TotalWeight = 0.0f;
        for (const FBarrierReward& Reward : Settings.BarrierRewards)
        {
            TotalWeight += (Reward.ActorClass && Reward.Weight > 0.0f) ? Reward.Weight : 0.0f;
        }
        float Roll = Stream.FRandRange(0.0f, TotalWeight);
        for (const FBarrierReward& Reward : Settings.BarrierRewards)
        {
            if (!Reward.ActorClass || Reward.Weight <= 0.0f)
            {
                continue;
            }
            Roll -= Reward.Weight;
            if (Roll <= 0.0f)
            {
                if (AActor* Placed = World->SpawnActor<AActor>(Reward.ActorClass, Barrier->GetRewardTransform(), Params))
                {
                    SpawnedActors.Add(Placed);
                }
                break;
            }
        }
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d of %d barriers walled off, %d markers sealed behind them."), Walled, Total, SealedMarkers.Num());
}

void AProcLevelGenerator::PlaceDoors(TArray<FDoorRoom>& Doorways)
{
    const UDamageSet* Set = Map.DamageSet;
    UWorld* World = GetWorld();
    if (Set == nullptr || !Set->DoorClass)
    {
        return;
    }

    // Its own stream, so the doors don't shift anything else the seed builds
    FRandomStream Stream(UsedSeed - 2);
    for (int32 Index = Doorways.Num() - 1; Index > 0; --Index)
    {
        Doorways.Swap(Index, Stream.RandRange(0, Index));
    }
    TArray<int32> Wanted;
    for (const FGeneratedArea& Area : Areas)
    {
        Wanted.Add(Stream.RandRange(Area.Settings.DoorCount.Min, FMath::Max(Area.Settings.DoorCount.Min, Area.Settings.DoorCount.Max)));
    }

    for (FDoorRoom& Doorway : Doorways)
    {
        AActor* Piece = Doorway.Piece.Get();
        Doorway.Area = Piece ? GetAreaAt(Piece->GetActorLocation()) : INDEX_NONE;
        if (!Areas.IsValidIndex(Doorway.Area) || Wanted[Doorway.Area] <= 0)
        {
            continue;
        }

        const FTransform Frame = Piece->GetActorTransform();
        const FLevelGenSettings& Settings = Areas[Doorway.Area].Settings;
        if (DoorRooms.ContainsByPredicate([&](const FDoorRoom& Other) { return FVector::DistSquared2D(Other.Room, Doorway.Room) < FMath::Square(Settings.DoorSpacing); }))
        {
            continue;
        }

        // A door whose broken remains leave no way in would seal whoever waits inside
        if (!LeavesWayIn(*Doorway.Look, Frame.GetScale3D()))
        {
            continue;
        }

        // The room has to be tall enough to stand in, and nothing that fell can lie across the way in
        if (Doorway.Height < Set->DoorWayIn.Y * 2.0f + Set->DoorStepUp || !IsRoomClear(Doorway, *Piece))
        {
            continue;
        }

        // A breakable centres its look over the actor, so the door goes where the middle of the piece's mesh was, stretched the same way
        const FBox Bounds = Doorway.Look->Intact ? Doorway.Look->Intact->GetBoundingBox() : FBox(FVector::ZeroVector, FVector::ZeroVector);
        const FTransform At(Frame.GetRotation(), Frame.TransformPosition(FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z)));
        ABreakable* Door = World->SpawnActorDeferred<ABreakable>(Set->DoorClass, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Door == nullptr)
        {
            continue;
        }
        Door->UseLook(*Doorway.Look, Frame.GetScale3D());
        Door->FinishSpawning(At);
        Piece->SetActorHiddenInGame(true);
        Piece->SetActorEnableCollision(false);
        SpawnedActors.Add(Door);
        CloseDoorRoom(Doorway);

        // Whatever waits inside isn't left standing in a fire
        for (TActorIterator<AHazardZone> It(World); It; ++It)
        {
            if (FVector::DistSquared2D(It->GetActorLocation(), Doorway.Room) < FMath::Square(Settings.DoorRoomClearRadius))
            {
                It->Destroy();
            }
        }
        DoorRooms.Add(Doorway);
        --Wanted[Doorway.Area];
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d doors into gutted buildings, from %d ground floor fronts that could take one."), DoorRooms.Num(), Doorways.Num());
}

void AProcLevelGenerator::CloseDoorRoom(const FDoorRoom& Room) const
{
    // A wall on each side of the door and a ceiling over it, so the door is the only way in
    const UDamageSet* Set = Map.DamageSet;
    UStaticMesh* Mesh = Set ? Set->RoomWallMesh.Get() : nullptr;
    if (Mesh == nullptr || Room.Depth <= 0.0f)
    {
        return;
    }
    const FRotator Rotation(0.0f, Room.Yaw, 0.0f);
    const FVector Out = Rotation.Vector();
    const FVector Along(-Out.Y, Out.X, 0.0f);
    const FBox Bounds = Mesh->GetBoundingBox();
    const FVector MeshSize = Bounds.GetSize().ComponentMax(FVector(1.0f));
    const float Thick = Set->RoomWallThickness;
    const float Overlap = Set->RoomWallOverlap;

    // Each block starts this far out from the core, sits this far along the front and this high off the floor
    const auto Block = [&](float FromCore, float FromMiddle, float FromFloor, const FVector& Size)
    {
        const FVector Scale = Size / MeshSize;
        const FVector Middle = Room.Back + Out * (FromCore + Size.X * 0.5f) + Along * FromMiddle + FVector(0.0f, 0.0f, FromFloor + Size.Z * 0.5f);
        SpawnWalkPiece(Mesh, Middle - Rotation.RotateVector(Bounds.GetCenter() * Scale), Rotation, Scale, Room.WallMaterial);
    };
    const float Long = Room.Depth + Overlap * 2.0f;
    for (const float Side : {-1.0f, 1.0f})
    {
        Block(-Overlap, Side * (Room.HalfWidth - Thick * 0.5f), 0.0f, FVector(Long, Thick, Room.Height));
    }
    Block(-Overlap, 0.0f, Room.Height - Thick, FVector(Long, Room.HalfWidth * 2.0f, Thick));
}

bool AProcLevelGenerator::LeavesWayIn(const FBreakableLook& Look, const FVector& Scale)
{
    const FVector2D Size = Map.DamageSet ? Map.DamageSet->DoorWayIn : FVector2D::ZeroVector;
    if (Size.X <= 0.0f || Size.Y <= 0.0f || Look.Broken == nullptr)
    {
        return true;
    }

    // The remains on their own, swept front to back across their width
    UStaticMeshComponent* Probe = NewObject<UStaticMeshComponent>(this);
    Probe->SetStaticMesh(Look.Broken);
    Probe->SetWorldTransform(FTransform(Look.BrokenRotation, Look.BrokenOffset, Scale));
    Probe->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
    Probe->RegisterComponent();
    const FBox Box = Look.Broken->GetBoundingBox().TransformBy(Probe->GetComponentTransform());
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(Size.X, Size.Y);
    const float Z = Box.Min.Z + Size.Y + 5.0f;
    bool bOpen = false;
    for (float Side = Box.Min.Y + Size.X; Side <= Box.Max.Y - Size.X && !bOpen; Side += 10.0f)
    {
        FHitResult Hit;
        bOpen = !Probe->SweepComponent(Hit, FVector(Box.Max.X + Size.X, Side, Z), FVector(Box.Min.X - Size.X, Side, Z), FQuat::Identity, Shape, true);
    }
    Probe->DestroyComponent();
    return bOpen;
}

bool AProcLevelGenerator::IsRoomClear(const FDoorRoom& Room, const AActor& Piece) const
{
    const UDamageSet* Set = Map.DamageSet;
    const FVector2D Size = Set ? Set->DoorWayIn : FVector2D::ZeroVector;
    if (Size.X <= 0.0f || Size.Y <= 0.0f)
    {
        return true;
    }

    // From the street just past the front to the middle of the room. The front itself becomes the door, so it doesn't count.
    const FVector Out = (Room.Room - Room.Back).GetSafeNormal2D();
    const FBox Front = Piece.GetComponentsBoundingBox();
    const float Outside = FVector::DotProduct(Front.GetCenter() - Room.Back, Out) + FMath::Abs(Out.X) * Front.GetExtent().X + FMath::Abs(Out.Y) * Front.GetExtent().Y;
    const FVector Lift(0.0f, 0.0f, Size.Y + Set->DoorStepUp);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(DoorRoom), true, &Piece);
    return !GetWorld()->SweepTestByChannel(Room.Back + Out * (Outside + Size.X) + Lift, Room.Room + Lift, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Size.X, Size.Y), Params);
}

void AProcLevelGenerator::FillDoorRooms(int32 Area)
{
    // Rooms nobody was placed in get something to find instead
    const TArray<FBarrierReward>& Rewards = Areas[Area].Settings.DoorRewards;
    FRandomStream Stream(HashCombine(GetTypeHash(UsedSeed), GetTypeHash(Area + 1)));
    float TotalWeight = 0.0f;
    for (const FBarrierReward& Reward : Rewards)
    {
        TotalWeight += (Reward.ActorClass && Reward.Weight > 0.0f) ? Reward.Weight : 0.0f;
    }

    for (FDoorRoom& Room : DoorRooms)
    {
        if (Room.bFilled || Room.Area != Area)
        {
            continue;
        }
        Room.bFilled = true;
        float Roll = Stream.FRandRange(0.0f, TotalWeight);
        for (const FBarrierReward& Reward : Rewards)
        {
            if (!Reward.ActorClass || Reward.Weight <= 0.0f)
            {
                continue;
            }
            Roll -= Reward.Weight;
            if (Roll <= 0.0f)
            {
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                if (AActor* Placed = GetWorld()->SpawnActor<AActor>(Reward.ActorClass, Room.Room + FVector(0.0f, 0.0f, Reward.HeightOffset), FRotator(0.0f, Room.Yaw, 0.0f), Params))
                {
                    SpawnedActors.Add(Placed);
                }
                break;
            }
        }
    }
}

void AProcLevelGenerator::PlaceGuards(const FMissionSpawnRule& Rule, AActor* Target, int32 Area, FRandomStream& Stream)
{
    if (Rule.GuardSets.Num() == 0 || Target == nullptr)
    {
        return;
    }

    // Sets are picked by weight. One that finds no room for any of its guards gives way to the others.
    TArray<int32> Untried;
    for (int32 Index = 0; Index < Rule.GuardSets.Num(); ++Index)
    {
        if (Rule.GuardSets[Index].Weight > 0.0f)
        {
            Untried.Add(Index);
        }
    }

    while (Untried.Num() > 0)
    {
        float Total = 0.0f;
        for (int32 Index : Untried)
        {
            Total += Rule.GuardSets[Index].Weight;
        }
        float Pick = Stream.FRandRange(0.0f, Total);
        int32 Chosen = Untried.Last();
        for (int32 Index : Untried)
        {
            Pick -= Rule.GuardSets[Index].Weight;
            if (Pick <= 0.0f)
            {
                Chosen = Index;
                break;
            }
        }
        Untried.Remove(Chosen);

        const FGuardSet& Set = Rule.GuardSets[Chosen];
        const int32 Placed = PlaceGuardSet(Rule, Set, Target, Area, Stream);
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %s got guard set %d, %d of its guards placed."), *Target->GetName(), Chosen, Placed);

        // An empty set leaves them free on purpose
        if (Placed > 0 || Set.Guards.Num() == 0)
        {
            return;
        }
    }
}

int32 AProcLevelGenerator::PlaceGuardSet(const FMissionSpawnRule& Rule, const FGuardSet& Set, AActor* Target, int32 Area, FRandomStream& Stream)
{
    int32 Placed = 0;
    UWorld* World = GetWorld();
    ASurvivor* Survivor = Cast<ASurvivor>(Target);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PlaceGuards), false, Target);

    // Guards face the way in, from the actor toward the area's start
    const float CellSize = Map.Catalog->CellSize;
    const FIntPoint Start = AreaStartCell(Area);
    const FVector StartWorld = GetActorLocation() + FVector(Start.X * CellSize, Start.Y * CellSize, 0.0f);
    FVector WayIn = (StartWorld - Target->GetActorLocation()).GetSafeNormal2D();
    if (WayIn.IsNearlyZero())
    {
        WayIn = Target->GetActorForwardVector().GetSafeNormal2D();
    }
    const float Facing = WayIn.Rotation().Yaw;

    // Walls are checked at waist height from the ground under the actor
    FHitResult Hit;
    const FVector Base = Target->GetActorLocation();
    float Ground = Base.Z;
    if (World->LineTraceSingleByChannel(Hit, Base, Base - FVector(0.0f, 0.0f, Rule.GuardGroundSearch), ECC_Visibility, Params))
    {
        Ground = Hit.ImpactPoint.Z;
    }
    const FVector Centre(Base.X, Base.Y, Ground + Rule.GuardWallCheckHeight);

    for (const FSpawnGuard& Guard : Set.Guards)
    {
        if (!Guard.ActorClass)
        {
            continue;
        }

        const float Arc = FMath::Clamp(Guard.ArcDegrees, 0.0f, 360.0f);
        const bool bRing = Arc >= 360.0f;
        int32 Count;
        if (Guard.Spacing > 0.0f)
        {
            const float Along = FMath::DegreesToRadians(Arc) * (Guard.Distance.Min + Guard.Distance.Max) * 0.5f;
            Count = FMath::Max(1, FMath::CeilToInt(Along / Guard.Spacing));
        }
        else
        {
            Count = Stream.RandRange(Guard.CountMin, FMath::Max(Guard.CountMin, Guard.CountMax));
        }

        for (int32 Index = 0; Index < Count; ++Index)
        {
            // Even steps over the arc. A full ring doesn't double up where it closes.
            float Offset = 0.0f;
            if (bRing)
            {
                Offset = 360.0f * Index / Count;
            }
            else if (Count > 1)
            {
                Offset = -Arc * 0.5f + Arc * Index / (Count - 1);
            }
            const float BaseYaw = Facing + Offset + Stream.FRandRange(-Guard.AngleJitter, Guard.AngleJitter);
            const float Reach = Stream.FRandRange(Guard.Distance.Min, Guard.Distance.Max);

            // The spot itself first, then a step either way round the actor each time there is no room
            float Yaw = BaseYaw;
            FVector Where;
            bool bFound = false;
            for (int32 Try = 0; Try <= Guard.Retries && !bFound; ++Try)
            {
                const int32 Step = (Try + 1) / 2;
                Yaw = BaseYaw + (Try % 2 == 1 ? Step : -Step) * Guard.RetryStep;
                bFound = FindGuardSpot(Rule, Guard, Centre, Yaw, Reach, Params, Where);
            }
            if (!bFound)
            {
                continue;
            }

            FActorSpawnParameters SpawnParams;
            SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            const FRotator Rotation(0.0f, Guard.bFaceOutward ? Yaw : Yaw + 180.0f, 0.0f);
            AActor* Spawned = World->SpawnActor<AActor>(Guard.ActorClass, Where, Rotation, SpawnParams);
            if (Spawned == nullptr)
            {
                continue;
            }

            // Later guards look past this one when checking for walls
            Params.AddIgnoredActor(Spawned);
            SpawnedActors.Add(Spawned);
            ++Placed;
            if (Survivor)
            {
                Survivor->AddGuard(Spawned);
            }
        }
    }
    return Placed;
}

bool AProcLevelGenerator::FindGuardSpot(const FMissionSpawnRule& Rule, const FSpawnGuard& Guard, const FVector& Centre, float Yaw, float Reach, const FCollisionQueryParams& Params, FVector& OutSpot) const
{
    const UWorld* World = GetWorld();
    const FVector Dir = FRotator(0.0f, Yaw, 0.0f).Vector();
    FHitResult Hit;

    // Pulled in short of any wall between the actor and the spot, or no room if that leaves too little
    if (World->LineTraceSingleByChannel(Hit, Centre, Centre + Dir * Reach, ECC_Visibility, Params))
    {
        Reach = Hit.Distance - Guard.WallGap;
        if (Reach < Guard.Distance.Min)
        {
            return false;
        }
    }
    FVector Spot = Centre + Dir * Reach;

    // Only in a gap with walls close on both sides, and moved to its middle so the guard fills it
    if (Guard.GapWidthMax > 0.0f)
    {
        const FVector Side = FVector::CrossProduct(Dir, FVector::UpVector);
        FHitResult Left, Right;
        if (!World->LineTraceSingleByChannel(Left, Spot, Spot + Side * Guard.GapWidthMax, ECC_Visibility, Params)
            || !World->LineTraceSingleByChannel(Right, Spot, Spot - Side * Guard.GapWidthMax, ECC_Visibility, Params)
            || Left.Distance + Right.Distance > Guard.GapWidthMax)
        {
            return false;
        }
        Spot += Side * (Left.Distance - Right.Distance) * 0.5f;
    }

    // Stood on the ground at that spot
    if (!World->LineTraceSingleByChannel(Hit, Spot + FVector(0.0f, 0.0f, Rule.GuardGroundDrop.Max), Spot + FVector(0.0f, 0.0f, Rule.GuardGroundDrop.Min), ECC_Visibility, Params))
    {
        return false;
    }
    OutSpot = Hit.ImpactPoint;
    return true;
}

void AProcLevelGenerator::PlaceGates()
{
    // One gate where each area joins onto the one before it
    const float CellSize = Map.Catalog->CellSize;
    for (int32 Area = 1; Area < Areas.Num(); ++Area)
    {
        FGeneratedArea& Joined = Areas[Area];

        // Which side of the earlier area's exit this area is on
        int32 Side = INDEX_NONE;
        for (int32 Dir = 0; Dir < 4; ++Dir)
        {
            if (Joined.StartCell - Joined.JoinCell == Directions[Dir])
            {
                Side = Dir;
                break;
            }
        }
        if (Side == INDEX_NONE)
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Area %d's exit and area %d's start aren't side by side. No gate."), Area, Area + 1);
            continue;
        }

        // The gate belongs to the mission it leads out of
        const UMissionDefinition* Before = Areas[Area - 1].Mission;
        TSubclassOf<AChainGate> SetClass;
        if (Before != nullptr)
        {
            SetClass = Before->GateClass;
        }
        UClass* GateClass = SetClass ? SetClass.Get() : AChainGate::StaticClass();
        if (!SetClass)
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: The mission before area %d sets no Gate Class. Using a plain invisible gate."), Area + 1);
        }

        // On the edge between the two cells, on the floor
        const FVector Location = GetActorLocation() + FVector(
            (Joined.JoinCell.X + Joined.StartCell.X) * 0.5f * CellSize,
            (Joined.JoinCell.Y + Joined.StartCell.Y) * 0.5f * CellSize,
            0.0f);

        // North is +X at yaw 0, and each side after it is a quarter turn clockwise. The gate faces into the new area.
        const FRotator Rotation(0.0f, Side * 90.0f, 0.0f);

        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Joined.GateIn = GetWorld()->SpawnActor<AChainGate>(GateClass, Location, Rotation, Params);
        if (Joined.GateIn == nullptr)
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Could not place the gate into area %d."), Area + 1);
            continue;
        }

        Joined.GateIn->FitToCell(CellSize);
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Gate %s into area %d placed between (%d, %d) and (%d, %d), facing yaw %.0f."),
            *GateClass->GetName(), Area + 1, Joined.JoinCell.X, Joined.JoinCell.Y, Joined.StartCell.X, Joined.StartCell.Y, Rotation.Yaw);
    }
}

void AProcLevelGenerator::PickBlockedStreets(FRandomStream& Stream)
{
    // Decide which unjoined neighbouring streets get a blocked street between them. The chunks aren't loaded yet, so this only picks where.
    BlockedEdges.Reset();

    auto IsStreet = [](const FCell& Cell)
        {
            return Cell.Role != EChunkRole::Filler && Cell.Role != EChunkRole::Border && Cell.Role != EChunkRole::BorderCorner;
        };

    TArray<FIntPoint> Keys;
    Cells.GetKeys(Keys);
    SortCells(Keys);

    for (const FIntPoint& Key : Keys)
    {
        const FCell& Mine = Cells.FindChecked(Key);
        const float Chance = Areas[Mine.Area].Settings.BlockedStreetChance;
        if (Chance <= 0.0f || !IsStreet(Mine))
        {
            continue;
        }

        // North and East only, so each pair is checked once
        for (int32 Dir = 0; Dir < 2; ++Dir)
        {
            const FCell* Theirs = Cells.Find(Key + Directions[Dir]);
            if (Theirs == nullptr || !IsStreet(*Theirs) || (Mine.OpenMask & (1 << Dir)) != 0)
            {
                continue;
            }
            if (Stream.FRand() < Chance)
            {
                BlockedEdges.Add({ Key, Dir });
            }
        }
    }

    if (BlockedEdges.Num() > 0 && !Map.BlockedStreetClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: %d blocked streets were picked but no Blocked Street Class is set. None will be placed."), BlockedEdges.Num());
        BlockedEdges.Reset();
    }
}

void AProcLevelGenerator::PlaceBlockedStreets()
{
    if (BlockedEdges.Num() == 0)
    {
        return;
    }

    const float CellSize = Map.Catalog->CellSize;
    int32 Placed = 0;
    for (const TPair<FIntPoint, int32>& Edge : BlockedEdges)
    {
        const FIntPoint Other = Edge.Key + Directions[Edge.Value];

        // Both chunks need a stub on the sides facing each other, or the gap would open into a solid building
        AChunkSideStub* MineStub = FindSideStub(Edge.Key, Edge.Value);
        AChunkSideStub* TheirStub = FindSideStub(Other, (Edge.Value + 2) % 4);
        if (MineStub == nullptr || TheirStub == nullptr)
        {
            UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: No side stub between (%d, %d) and (%d, %d). Left as buildings."), Edge.Key.X, Edge.Key.Y, Other.X, Other.Y);
            continue;
        }

        MineStub->OpenGap();
        TheirStub->OpenGap();

        // On the edge between the two cells, on the floor, facing across it
        const FVector Location = GetActorLocation() + FVector(
            (Edge.Key.X + Other.X) * 0.5f * CellSize,
            (Edge.Key.Y + Other.Y) * 0.5f * CellSize,
            0.0f);
        const FRotator Rotation(0.0f, Edge.Value * 90.0f, 0.0f);

        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if (GetWorld()->SpawnActor<AActor>(Map.BlockedStreetClass, Location, Rotation, Params))
        {
            ++Placed;
        }
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d of %d blocked streets placed."), Placed, BlockedEdges.Num());
}

void AProcLevelGenerator::ShowEdgeFronts()
{
    // Every edge front is checked before any is shown, so one front's sidewalk can't block the next one's check
    TArray<AChunkEdgeFront*> All;
    TArray<AChunkEdgeFront*> Clear;
    TArray<AChunkEdgeFront*> WalkClear;
    int32 Total = 0;
    for (const TPair<FIntPoint, TWeakObjectPtr<ULevelStreamingDynamic>>& Pair : CellLevels)
    {
        const ULevel* Level = Pair.Value.IsValid() ? Pair.Value->GetLoadedLevel() : nullptr;
        if (Level == nullptr)
        {
            continue;
        }

        for (AActor* Actor : Level->Actors)
        {
            AChunkEdgeFront* Edge = Cast<AChunkEdgeFront>(Actor);
            if (Edge == nullptr)
            {
                continue;
            }
            ++Total;
            All.Add(Edge);
            const bool bClear = Edge->IsClear();
            if (bClear)
            {
                Clear.Add(Edge);
            }

            // The sidewalk only needs its own strip, so it can show when the fronts stay bare
            if (bClear || Edge->IsWalkClear())
            {
                WalkClear.Add(Edge);
            }
        }
    }

    for (AChunkEdgeFront* Edge : Clear)
    {
        Edge->Show();
    }
    for (AChunkEdgeFront* Edge : WalkClear)
    {
        Edge->ShowWalk();
    }
    JoinEdgeWalks(WalkClear);
    CapEdgeWalks(All, WalkClear);

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d of %d edge fronts face open ground and are shown, %d sidewalks shown."), Clear.Num(), Total, WalkClear.Num());
}

void AProcLevelGenerator::JoinEdgeWalks(const TArray<AChunkEdgeFront*>& Fronts) const
{
    // The box round a front's shown sidewalk pieces
    auto WalkBounds = [](const AChunkEdgeFront* Front)
    {
        FBox Box(ForceInit);
        for (const AActor* Piece : Front->WalkPieces)
        {
            if (IsValid(Piece))
            {
                Box += Piece->GetComponentsBoundingBox();
            }
        }
        return Box;
    };

    int32 Joined = 0;
    for (int32 I = 0; I < Fronts.Num(); ++I)
    {
        for (int32 J = I + 1; J < Fronts.Num(); ++J)
        {
            const AChunkEdgeFront* A = Fronts[I];
            const AChunkEdgeFront* B = Fronts[J];
            const UChunkThemeKit* Kit = A->Kit ? A->Kit.Get() : B->Kit.Get();
            const FVector NormalA = A->GetActorForwardVector();
            const FVector NormalB = B->GetActorForwardVector();
            if (Kit == nullptr || Kit->InnerCorner == nullptr || FMath::Abs(FVector::DotProduct(NormalA, NormalB)) > 0.1f)
            {
                continue;
            }
            const FBox BoxA = WalkBounds(A);
            const FBox BoxB = WalkBounds(B);
            if (!BoxA.IsValid || !BoxB.IsValid)
            {
                continue;
            }

            // Each wall stands at the back of its sidewalk, and the corner is where the two walls cross
            const float WallA = FVector::DotProduct(BoxA.GetCenter(), NormalA) - FVector::DotProduct(BoxA.GetExtent(), NormalA.GetAbs());
            const float WallB = FVector::DotProduct(BoxB.GetCenter(), NormalB) - FVector::DotProduct(BoxB.GetExtent(), NormalB.GetAbs());
            FVector Corner = NormalA * WallA + NormalB * WallB;
            Corner.Z = FMath::Min(BoxA.Min.Z, BoxB.Min.Z) - Kit->InnerCorner->GetBoundingBox().Min.Z;

            // Both sidewalks reach the corner, each lying out in front of the other's wall, so they meet inside it
            const float Tolerance = A->WalkDepth * 0.1f;
            if (!BoxA.ExpandBy(Tolerance).IsInsideXY(Corner) || !BoxB.ExpandBy(Tolerance).IsInsideXY(Corner)
                || FVector::DotProduct(BoxB.GetCenter() - Corner, NormalA) <= 0.0f || FVector::DotProduct(BoxA.GetCenter() - Corner, NormalB) <= 0.0f)
            {
                continue;
            }

            // Scaled like the dressed corners, so the outer one spans the sidewalk's depth
            const float CornerScale = Kit->OuterCorner ? A->WalkDepth / Kit->OuterCorner->GetBoundingBox().Max.X : 1.0f;
            const float InnerLength = Kit->InnerCorner->GetBoundingBox().Max.X * CornerScale;
            const FRotator Frame = FVector::CrossProduct(NormalA, NormalB).Z > 0.0f ? FRotationMatrix::MakeFromXY(NormalA, NormalB).Rotator() : FRotationMatrix::MakeFromXY(NormalB, NormalA).Rotator();
            SpawnWalkPiece(Kit->InnerCorner, Corner, Frame, FVector(CornerScale, CornerScale, 1.0f), nullptr);

            // Each sidewalk runs away from the corner along the other's normal, and gives the corner piece its first stretch
            const TPair<const AChunkEdgeFront*, FVector> Sides[] = { { A, NormalB }, { B, NormalA } };
            for (const TPair<const AChunkEdgeFront*, FVector>& Side : Sides)
            {
                const FVector Along = Side.Value;
                for (AActor* Piece : Side.Key->WalkPieces)
                {
                    if (!IsValid(Piece))
                    {
                        continue;
                    }
                    const FBox Box = Piece->GetComponentsBoundingBox();
                    const float Reach = FVector::DotProduct(Box.GetExtent(), Along.GetAbs());
                    const float Near = FVector::DotProduct(Box.GetCenter() - Corner, Along) - Reach;
                    const float Far = Near + Reach * 2.0f;
                    if (Near >= InnerLength - 1.0f)
                    {
                        continue;
                    }
                    Piece->SetActorHiddenInGame(true);
                    Piece->SetActorEnableCollision(false);

                    // A piece running on past the corner piece comes back shortened to start where it ends, its far end kept where it was
                    AStaticMeshActor* MeshPiece = Cast<AStaticMeshActor>(Piece);
                    if (MeshPiece == nullptr || Far <= InnerLength + 1.0f)
                    {
                        continue;
                    }
                    const FTransform& Transform = Piece->GetActorTransform();
                    int32 Axis = 0;
                    for (int32 K = 1; K < 3; ++K)
                    {
                        if (FMath::Abs(FVector::DotProduct(Transform.GetUnitAxis(EAxis::Type(K + 1)), Along)) > FMath::Abs(FVector::DotProduct(Transform.GetUnitAxis(EAxis::Type(Axis + 1)), Along)))
                        {
                            Axis = K;
                        }
                    }
                    const float Shrink = (Far - InnerLength) / (Far - Near);
                    const float Pivot = FVector::DotProduct(Transform.GetLocation() - Corner, Along);
                    FVector Scale = Transform.GetScale3D();
                    Scale[Axis] *= Shrink;
                    UStaticMeshComponent* Component = MeshPiece->GetStaticMeshComponent();
                    SpawnWalkPiece(Component->GetStaticMesh(), Transform.GetLocation() + Along * (1.0f - Shrink) * (Far - Pivot), Transform.Rotator(), Scale, Component->GetMaterial(0));
                }
            }
            ++Joined;
        }
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d inner corners placed where edge front sidewalks meet."), Joined);
}

void AProcLevelGenerator::CapEdgeWalks(const TArray<AChunkEdgeFront*>& Fronts, const TArray<AChunkEdgeFront*>& Shown) const
{
    // The box round a front's sidewalk pieces, hidden ones included
    auto WalkBounds = [](const AChunkEdgeFront* Front)
    {
        FBox Box(ForceInit);
        for (const AActor* Piece : Front->WalkPieces)
        {
            if (IsValid(Piece))
            {
                Box += Piece->GetComponentsBoundingBox(true);
            }
        }
        return Box;
    };

    int32 Capped = 0;
    for (const AChunkEdgeFront* Front : Fronts)
    {
        const UChunkThemeKit* Kit = Front->Kit;
        const FBox Box = WalkBounds(Front);
        if (Shown.Contains(Front) || Kit == nullptr || Kit->WalkCap == nullptr || !Box.IsValid)
        {
            continue;
        }
        const FVector Normal = Front->GetActorForwardVector();
        const float Wall = FVector::DotProduct(Box.GetCenter(), Normal) - FVector::DotProduct(Box.GetExtent(), Normal.GetAbs());
        const FBox CapBox = Kit->WalkCap->GetBoundingBox();

        for (const float Sign : { -1.0f, 1.0f })
        {
            // The start of this hidden sidewalk on the wall line, looking along the wall into it
            const FVector Dir = Front->GetActorRightVector() * Sign;
            FVector End = Box.GetCenter() - Dir * FVector::DotProduct(Box.GetExtent(), Dir.GetAbs());
            End += Normal * (Wall - FVector::DotProduct(End, Normal));

            // A sidewalk stops here when its top is found just behind the start and a sidewalk's width further back, low enough not to be a building
            const float Floor = Box.Min.Z;
            auto IsWalkTop = [&](const FVector& At)
            {
                FHitResult Hit;
                return GetWorld()->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Floor + Kit->SidewalkHeight * 3.0f), FVector(At.X, At.Y, Floor - 1.0f), FCollisionObjectQueryParams(ECC_WorldStatic))
                    && Hit.ImpactPoint.Z >= Floor + Kit->SidewalkHeight * 0.5f && Hit.ImpactPoint.Z <= Floor + Kit->SidewalkHeight * 2.0f;
            };
            const FVector Behind = End - Dir * Front->WalkDepth * 0.1f + Normal * Kit->SidewalkWidth * 0.5f;
            if (!IsWalkTop(Behind) || !IsWalkTop(Behind - Dir * Kit->SidewalkWidth))
            {
                continue;
            }

            // The cap needs the road clear from half a sidewalk out from the wall, past the facade's pillars, like a join does
            const FQuat Frame = FRotationMatrix::MakeFromXY(Normal, Dir).ToQuat();
            const float Near = Kit->SidewalkWidth * 0.5f;
            const FVector Half((CapBox.Max.X - Near) * 0.5f, CapBox.GetExtent().Y, Front->WalkDepth * 0.5f);
            const FVector Centre = End + Frame.RotateVector(FVector((CapBox.Max.X + Near) * 0.5f, CapBox.GetCenter().Y, 0.0f)) + FVector::UpVector * (Kit->SidewalkHeight * 2.0f + Half.Z);
            if (GetWorld()->OverlapAnyTestByObjectType(Centre, Frame, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(Half)))
            {
                continue;
            }

            // Mirrored where its +Y would run back along this sidewalk instead of out past its end
            const bool bMirror = FVector::CrossProduct(Normal, Dir).Z < 0.0f;
            End.Z = Box.Min.Z - CapBox.Min.Z;
            SpawnWalkPiece(Kit->WalkCap, End, FRotationMatrix::MakeFromXY(Normal, bMirror ? -Dir : Dir).Rotator(), FVector(1.0f, bMirror ? -1.0f : 1.0f, 1.0f), nullptr);
            ++Capped;
        }
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d edge front sidewalks capped where the next stretch stays hidden."), Capped);
}

void AProcLevelGenerator::JoinWalkEnds()
{
    // Every sidewalk end is gathered first, so each one can look for its partner in the next chunk
    TArray<AChunkWalkEnd*> Ends;
    for (const TPair<FIntPoint, TWeakObjectPtr<ULevelStreamingDynamic>>& Pair : CellLevels)
    {
        const ULevel* Level = Pair.Value.IsValid() ? Pair.Value->GetLoadedLevel() : nullptr;
        if (Level == nullptr)
        {
            continue;
        }
        for (AActor* Actor : Level->Actors)
        {
            AChunkWalkEnd* End = Cast<AChunkWalkEnd>(Actor);
            if (End && End->Kit && End->SlabMesh)
            {
                Ends.Add(End);
            }
        }
    }

    int32 Joined = 0;
    for (const AChunkWalkEnd* Behind : Ends)
    {
        const FVector Out = Behind->Out();
        const FVector Road = Behind->Road();
        // Ends less than half a curb apart are on the same line
        const float Tolerance = Behind->CurbWidth * 0.5f;
        // The edge line runs the length of the map, so the partner is the one nearest across it
        TOptional<float> Nearest;
        for (const AChunkWalkEnd* Ahead : Ends)
        {
            // The next chunk's sidewalk coming back the other way along the same edge, with its road on the same side
            const FVector Delta = Ahead->GetActorLocation() - Behind->GetActorLocation();
            if (Ahead == Behind || FVector::DotProduct(Ahead->Out(), Out) > -0.9f || FVector::DotProduct(Ahead->Road(), Road) < 0.9f
                || FMath::Abs(FVector::DotProduct(Delta, Out)) > Tolerance)
            {
                continue;
            }
            const float Step = FVector::DotProduct(Delta, Road);
            if (!Nearest.IsSet() || FMath::Abs(Step) < FMath::Abs(Nearest.GetValue()))
            {
                Nearest = Step;
            }
        }

        // Its front stands further out into the road, so this sidewalk runs into its wall. The other way round, that end does the joining.
        if (Nearest.IsSet() && Nearest.GetValue() > Tolerance && Nearest.GetValue() <= Behind->Kit->WalkJoinMaxStep && PlaceWalkJoin(*Behind, Nearest.GetValue()))
        {
            ++Joined;
        }
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d of %d sidewalk ends joined to the next chunk's sidewalk."), Joined, Ends.Num());
}

bool AProcLevelGenerator::PlaceWalkJoin(const AChunkWalkEnd& End, float Step) const
{
    const UChunkThemeKit* Kit = End.Kit;
    const FVector Out = End.Out();
    const FVector Road = End.Road();
    const FVector Base = End.GetActorLocation();
    const float Depth = End.Depth;
    const float CurbWidth = End.CurbWidth;
    const float Height = Kit->SidewalkHeight;

    // Across the road, from this sidewalk's curb line to the next one's road edge, and back from the chunk's edge by a sidewalk's depth
    const float Near = Depth - CurbWidth;
    const float Far = Step + Depth;
    const FRotator Frame = FRotationMatrix::MakeFromXY(Out, Road).Rotator();

    // Anything standing on the road there means the chunks were never meant to meet like this. The box keeps a curb's width off the edge, where the next block's wall and pillars stand.
    const FVector BoxCentre = Base + Road * (Near + Far) * 0.5f - Out * (Depth + CurbWidth) * 0.5f + FVector::UpVector * (Height * 2.0f + Depth * 0.5f);
    const FVector BoxHalf((Depth - CurbWidth) * 0.5f, (Far - Near) * 0.5f, Depth * 0.5f);
    if (GetWorld()->OverlapAnyTestByObjectType(BoxCentre, Frame.Quaternion(), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(BoxHalf)))
    {
        return false;
    }

    // A step the jog piece was built for gets that piece alone, bending this sidewalk's curb out to the next one's
    if (Kit->WalkJog && FMath::Abs(Step - Kit->WalkJogStep) <= CurbWidth * 0.5f)
    {
        // Its X runs toward the road and its Y back from the edge, mirrored where that would turn it face down
        const bool bMirror = FVector::CrossProduct(Road, -Out).Z < 0.0f;
        SpawnWalkPiece(Kit->WalkJog, Base, FRotationMatrix::MakeFromXY(Road, bMirror ? Out : -Out).Rotator(), FVector(1.0f, bMirror ? -1.0f : 1.0f, 1.0f), nullptr);
        for (AActor* Piece : End.EndCurb)
        {
            if (Piece)
            {
                Piece->SetActorHiddenInGame(true);
                Piece->SetActorEnableCollision(false);
            }
        }
        return true;
    }

    // Corner pieces are scaled so the outer one spans the sidewalk's depth, like the dressed ones. The inner one reaches as far past it as it was built to.
    const float CornerScale = Kit->OuterCorner ? Depth / Kit->OuterCorner->GetBoundingBox().Max.X : 1.0f;
    const float InnerLength = Kit->InnerCorner ? Kit->InnerCorner->GetBoundingBox().Max.X * CornerScale : 0.0f;
    // The outer corner turns the curb round the next block's front, where the step clears this sidewalk's slab
    const bool bOuter = Kit->OuterCorner && Step >= Near;
    // The inner corner bends this sidewalk into the join, where the step holds it short of the outer corner
    const bool bInner = bOuter && Kit->InnerCorner && Step >= InnerLength && End.EndWalk.Num() > 0;

    // A corner's X and Y run out along the two fronts' normals, turned so it stays face up
    auto CornerFrame = [](const FVector& A, const FVector& B)
    {
        return FVector::CrossProduct(A, B).Z > 0.0f ? FRotationMatrix::MakeFromXY(A, B).Rotator() : FRotationMatrix::MakeFromXY(B, A).Rotator();
    };

    // Straight part, from the end of this sidewalk's slab or its inner corner, to the outer corner or the next sidewalk's road edge
    const float From = bInner ? InnerLength : Near;
    const float To = bOuter ? Step : Far;
    const float SlabAlong = Depth - CurbWidth;
    const float SlabAcross = (bOuter ? To : To - CurbWidth) - From;
    if (SlabAcross > 1.0f)
    {
        const FVector SlabSize = End.SlabMesh->GetBoundingBox().GetSize();
        const FVector SlabCentre = Base + Road * (From + SlabAcross * 0.5f) - Out * SlabAlong * 0.5f + FVector::UpVector * Height * 0.5f;
        SpawnWalkPiece(End.SlabMesh, SlabCentre, Frame, FVector(SlabAlong / SlabSize.X, SlabAcross / SlabSize.Y, Height / SlabSize.Z), Kit->SidewalkMaterial);
    }

    // Curbs face the road along their X and run along their Y, like the dressed ones
    if (Kit->Curb)
    {
        const float CurbLength = Kit->Curb->GetBoundingBox().GetSize().Y;
        // Along the join's road side
        if (To - From > 1.0f)
        {
            const FVector Front = Base + Road * (From + To) * 0.5f - Out * (Depth - CurbWidth * 0.5f);
            SpawnWalkPiece(Kit->Curb, Front, FRotationMatrix::MakeFromX(-Out).Rotator(), FVector(1.0f, (To - From) / CurbLength, 1.0f), nullptr);
        }
        // Without an outer corner, carrying the next sidewalk's curb line up to the edge
        if (!bOuter)
        {
            const FVector Side = Base + Road * (Far - CurbWidth * 0.5f) - Out * SlabAlong * 0.5f;
            SpawnWalkPiece(Kit->Curb, Side, FRotationMatrix::MakeFromX(Road).Rotator(), FVector(1.0f, SlabAlong / CurbLength, 1.0f), nullptr);
        }
    }

    // The outer corner stands on the next block's front corner, the inner one where this sidewalk's front meets that block's side
    if (bOuter)
    {
        SpawnWalkPiece(Kit->OuterCorner, Base + Road * Step, CornerFrame(-Out, Road), FVector(CornerScale, CornerScale, 1.0f), nullptr);
    }
    if (bInner)
    {
        SpawnWalkPiece(Kit->InnerCorner, Base, CornerFrame(Road, -Out), FVector(CornerScale, CornerScale, 1.0f), nullptr);
    }

    // The join covers where this sidewalk's last stretch of curb stood, and the inner corner where its last slab and curb were
    TArray<TObjectPtr<AActor>> Covered = End.EndCurb;
    if (bInner)
    {
        Covered.Append(End.InnerCurb);
        Covered.Append(End.EndWalk);
    }
    for (AActor* Piece : Covered)
    {
        if (Piece)
        {
            Piece->SetActorHiddenInGame(true);
            Piece->SetActorEnableCollision(false);
        }
    }
    return true;
}

AActor* AProcLevelGenerator::SpawnWalkPiece(UStaticMesh* Mesh, const FVector& Location, const FRotator& Rotation, const FVector& Scale, UMaterialInterface* Material) const
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AStaticMeshActor* Piece = GetWorld()->SpawnActor<AStaticMeshActor>(Location, Rotation, Params);
    if (Piece == nullptr)
    {
        return nullptr;
    }

    // A static mesh can't be swapped on a static component in play, so the piece is movable
    UStaticMeshComponent* Component = Piece->GetStaticMeshComponent();
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetStaticMesh(Mesh);
    if (Material)
    {
        Component->SetMaterial(0, Material);
    }
    Piece->SetActorScale3D(Scale);
    return Piece;
}

void AProcLevelGenerator::PlaceDisaster(FRandomStream& Stream)
{
    Disaster = Map.Disasters.Num() > 0 ? Map.Disasters[Stream.RandRange(0, Map.Disasters.Num() - 1)] : nullptr;
    DisasterMarks.Reset();
    if (Disaster == nullptr || CellLevels.Num() == 0)
    {
        return;
    }

    // Marks start on the streets, never out in the filler or border. Sorted so the same seed lands in the same place whatever order the chunks came in.
    TArray<FIntPoint> Keys;
    for (const TPair<FIntPoint, FCell>& Pair : Cells)
    {
        if (Pair.Value.Role != EChunkRole::Filler && Pair.Value.Role != EChunkRole::Border && Pair.Value.Role != EChunkRole::BorderCorner)
        {
            Keys.Add(Pair.Key);
        }
    }
    if (Keys.Num() == 0)
    {
        return;
    }
    Keys.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
    const float CellSize = Map.Catalog->CellSize;
    const FVector2D Origin(GetActorLocation());
    auto RandomPoint = [&Stream, &Keys, &Origin, CellSize]()
    {
        const FIntPoint& Key = Keys[Stream.RandRange(0, Keys.Num() - 1)];
        return Origin + FVector2D(Key.X + Stream.FRandRange(-0.5f, 0.5f), Key.Y + Stream.FRandRange(-0.5f, 0.5f)) * CellSize;
    };

    for (const FDisasterImpact& Impact : Disaster->Impacts)
    {
        for (int32 Count = Stream.RandRange(Impact.MinCount, FMath::Max(Impact.MinCount, Impact.MaxCount)); Count > 0; --Count)
        {
            FDisasterMark& Mark = DisasterMarks.AddDefaulted_GetRef();
            Mark.Points.Add(RandomPoint());
            Mark.Core = Impact.CoreRadius;
            Mark.Reach = Impact.Reach;
        }
    }

    // Each path heads off toward another spot in the city, turning a little at every stretch
    for (const FDisasterPath& Path : Disaster->Paths)
    {
        for (int32 Count = Stream.RandRange(Path.MinCount, FMath::Max(Path.MinCount, Path.MaxCount)); Count > 0; --Count)
        {
            FDisasterMark& Mark = DisasterMarks.AddDefaulted_GetRef();
            FVector2D At = RandomPoint();
            const FVector2D Toward = RandomPoint() - At;
            float Heading = Toward.IsNearlyZero() ? Stream.FRandRange(-PI, PI) : FMath::Atan2(Toward.Y, Toward.X);
            Mark.Points.Add(At);
            for (float Left = Stream.FRandRange(Path.MinLength, FMath::Max(Path.MinLength, Path.MaxLength)); Left > 0.0f; Left -= Path.StepLength)
            {
                At += FVector2D(FMath::Cos(Heading), FMath::Sin(Heading)) * FMath::Min(Left, Path.StepLength);
                Mark.Points.Add(At);
                Heading += FMath::DegreesToRadians(Stream.FRandRange(-Path.MaxTurn, Path.MaxTurn));
            }
            Mark.Core = Path.CoreWidth;
            Mark.Reach = Path.Reach;
        }
    }
    DamageNoiseOffset = FVector2D(Stream.FRandRange(0.0f, 1000.0f), Stream.FRandRange(0.0f, 1000.0f));
}

int32 AProcLevelGenerator::DamageLevelAt(const FVector& Location) const
{
    const UDamageSet* Set = Map.DamageSet;
    if (Set == nullptr || DisasterMarks.Num() == 0 || Set->Levels.Num() < 2)
    {
        return 0;
    }

    // Full strength inside a mark's core, fading to nothing across its reach
    const FVector2D At(Location);
    float Strength = 0.0f;
    for (const FDisasterMark& Mark : DisasterMarks)
    {
        float Distance = FVector2D::Distance(At, Mark.Points[0]);
        for (int32 Point = 1; Point < Mark.Points.Num(); ++Point)
        {
            const FVector Closest = FMath::ClosestPointOnSegment(FVector(At, 0.0f), FVector(Mark.Points[Point - 1], 0.0f), FVector(Mark.Points[Point], 0.0f));
            Distance = FMath::Min(Distance, FVector2D::Distance(At, FVector2D(Closest)));
        }
        Strength = FMath::Max(Strength, 1.0f - FMath::Clamp((Distance - Mark.Core) / Mark.Reach, 0.0f, 1.0f));
    }
    if (Strength <= 0.0f)
    {
        return 0;
    }

    // Noise pushes the edges between levels in and out so they don't read as rings
    const int32 Worst = Set->Levels.Num() - 1;
    const float Noise = FMath::PerlinNoise2D(At / Set->EdgeNoiseSize + DamageNoiseOffset) * Set->EdgeNoise;
    return FMath::Clamp(FMath::RoundToInt(Strength * Worst + Noise), Strength >= 1.0f ? Worst : 0, Worst);
}

const FDamageLevel* AProcLevelGenerator::DamageAt(const FVector& Location) const
{
    if (Map.DamageSet == nullptr || DisasterMarks.Num() == 0 || Map.DamageSet->Levels.Num() == 0)
    {
        return nullptr;
    }
    return &Map.DamageSet->Levels[DamageLevelAt(Location)];
}

void AProcLevelGenerator::ApplyDamage()
{
    // Its own stream, so picking the disaster doesn't shift anything else the seed builds
    FRandomStream Stream(UsedSeed - 1);
    PlaceDisaster(Stream);
    const UDamageSet* Set = Map.DamageSet;
    if (Disaster == nullptr || Set == nullptr || Set->Levels.Num() < 2)
    {
        return;
    }

    TMap<const UStaticMesh*, const FDamagedMesh*> Meshes;
    for (const FDamagedMesh& Entry : Set->Meshes)
    {
        if (Entry.Clean)
        {
            Meshes.Add(Entry.Clean, &Entry);
        }
    }
    TMap<const UMaterialInterface*, const FDamagedMaterial*> Materials;
    for (const FDamagedMaterial& Entry : Set->Materials)
    {
        if (Entry.Clean)
        {
            Materials.Add(Entry.Clean, &Entry);
        }
    }

    const float Ground = GetActorLocation().Z;
    TArray<FDoorRoom> Doorways;
    TArray<int32> Swapped;
    Swapped.SetNumZeroed(Set->Levels.Num());
    int32 Lowered = 0;
    for (const TPair<FIntPoint, TWeakObjectPtr<ULevelStreamingDynamic>>& Pair : CellLevels)
    {
        const ULevel* Level = Pair.Value.IsValid() ? Pair.Value->GetLoadedLevel() : nullptr;
        if (Level == nullptr)
        {
            continue;
        }
        TArray<AStaticMeshActor*> Pieces;
        for (AActor* Actor : Level->Actors)
        {
            AStaticMeshActor* Piece = Cast<AStaticMeshActor>(Actor);
            if (Piece && !Piece->IsHidden() && Piece->GetStaticMeshComponent()->GetStaticMesh())
            {
                Pieces.Add(Piece);
            }
        }

        // Fronts go first, so the cores know what is left standing in front of them
        FRandomStream CellStream(HashCombine(GetTypeHash(Pair.Key), GetTypeHash(UsedSeed)));
        TArray<FStandingPiece> Standing;
        TArray<TPair<AStaticMeshActor*, int32>> Cores;
        for (AStaticMeshActor* Piece : Pieces)
        {
            UStaticMeshComponent* Component = Piece->GetStaticMeshComponent();
            const FBox Box = Piece->GetComponentsBoundingBox();
            const int32 Index = DamageLevelAt(Box.GetCenter());
            if (Index == 0)
            {
                continue;
            }
            const FDamageLevel& Damage = Set->Levels[Index];
            const FTransform Frame = Component->GetComponentTransform();

            // Front pieces swap for their damaged version, and upper floors come down at the worst levels
            if (const FDamagedMesh* const* Found = Meshes.Find(Component->GetStaticMesh()))
            {
                UStaticMesh* Mesh = (*Found)->Damaged.IsValidIndex(Index - 1) ? (*Found)->Damaged[Index - 1].Get() : nullptr;
                const FBox Left = Mesh ? Mesh->GetBoundingBox().TransformBy(Frame) : FBox(ForceInit);
                const bool bFallen = Damage.StandingHeight > 0.0f && Left.GetCenter().Z - Ground > Damage.StandingHeight;
                if (Mesh && !bFallen)
                {
                    if (AActor* Spawned = SpawnWalkPiece(Mesh, Frame.GetLocation(), Frame.Rotator(), Frame.GetScale3D(), nullptr))
                    {
                        const TArray<FBreakableLook>& Doors = (*Found)->Doors;
                        const FBreakableLook* Door = Doors.IsValidIndex(Index - 1) && Doors[Index - 1].Broken ? &Doors[Index - 1] : nullptr;
                        Standing.Add({Spawned, Left, Frame.GetUnitAxis(EAxis::X), Door});
                    }
                }
                Piece->SetActorHiddenInGame(true);
                Piece->SetActorEnableCollision(false);
                ++Swapped[Index];
                continue;
            }

            // Cores and roofs burn, and only pieces with a material in the set count as one
            bool bCore = false;
            for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
            {
                const FDamagedMaterial* const* Burnt = Materials.Find(Component->GetMaterial(Slot));
                if (Burnt == nullptr)
                {
                    continue;
                }
                bCore = true;
                if ((*Burnt)->Damaged.IsValidIndex(Index - 1) && (*Burnt)->Damaged[Index - 1])
                {
                    Component->SetMaterial(Slot, (*Burnt)->Damaged[Index - 1]);
                }
            }
            if (bCore)
            {
                Cores.Emplace(Piece, Index);
            }
        }

        DropUnsupported(Standing);
        for (const TPair<AStaticMeshActor*, int32>& Core : Cores)
        {
            if (WreckCore(*Core.Key, Core.Value, Standing, CellStream, Doorways))
            {
                ++Lowered;
            }
        }
    }

    PlaceDoors(Doorways);

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %s left %d marks, lowered %d cores and roofs."), *Disaster->GetName(), DisasterMarks.Num(), Lowered);
    for (int32 Index = 1; Index < Swapped.Num(); ++Index)
    {
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: %d front pieces at %s."), Swapped[Index], *Set->Levels[Index].Name.ToString());
    }
}

void AProcLevelGenerator::DropUnsupported(TArray<FStandingPiece>& Standing) const
{
    // A front piece with nothing left under it comes down too, lowest first so whole stacks go together
    const UDamageSet* Set = Map.DamageSet;
    const float Ground = GetActorLocation().Z;
    Standing.Sort([](const FStandingPiece& A, const FStandingPiece& B) { return A.Box.Min.Z < B.Box.Min.Z; });
    TArray<FStandingPiece> Kept;
    for (const FStandingPiece& Piece : Standing)
    {
        const FVector Side = FVector::CrossProduct(FVector::UpVector, Piece.Facing).GetSafeNormal();
        const auto Span = [&Side](const FBox& Box)
        {
            const float Mid = FVector::DotProduct(Box.GetCenter(), Side);
            const float Half = FMath::Abs(Side.X) * Box.GetExtent().X + FMath::Abs(Side.Y) * Box.GetExtent().Y;
            return FVector2D(Mid - Half, Mid + Half);
        };
        const FVector2D Mine = Span(Piece.Box);
        bool bHeld = Piece.Box.Min.Z - Ground < Set->GroundTolerance;
        for (int32 Below = 0; !bHeld && Below < Kept.Num(); ++Below)
        {
            const FStandingPiece& Other = Kept[Below];
            const bool bSameFace = FMath::Abs(FVector::DotProduct(Other.Facing, Piece.Facing)) > 0.9f
                && FMath::Abs(FVector::DotProduct(Other.Box.GetCenter() - Piece.Box.GetCenter(), Piece.Facing)) < Set->FrontReach;
            const FVector2D Theirs = Span(Other.Box);
            bHeld = bSameFace
                && Other.Box.Min.Z < Piece.Box.Min.Z
                && Other.Box.Max.Z >= Piece.Box.Min.Z - Set->SupportGap
                && FMath::Min(Mine.Y, Theirs.Y) - FMath::Max(Mine.X, Theirs.X) > Set->SupportOverlap;
        }
        if (bHeld)
        {
            Kept.Add(Piece);
        }
        else if (AActor* Actor = Piece.Actor.Get())
        {
            Actor->SetActorHiddenInGame(true);
            Actor->SetActorEnableCollision(false);
        }
    }
    Standing = MoveTemp(Kept);
}

bool AProcLevelGenerator::WreckCore(AStaticMeshActor& Core, int32 Index, const TArray<FStandingPiece>& Standing, FRandomStream& Stream, TArray<FDoorRoom>& Doorways) const
{
    const UDamageSet* Set = Map.DamageSet;
    const FDamageLevel& Damage = Set->Levels[Index];
    const float Ground = GetActorLocation().Z;
    UStaticMeshComponent* Component = Core.GetStaticMeshComponent();
    const FBox Box = Core.GetComponentsBoundingBox();
    const FTransform Frame = Component->GetComponentTransform();
    const bool bRoof = Box.GetSize().Z < Set->MinStoreyHeight;

    // The fronts hung on each side of this core: how high they still stand, and where each storey starts
    struct FCoreSide
    {
        FVector Out;
        bool bFronts = false;
        float Top = 0.0f;
        TArray<float> Storeys;
        TArray<const FStandingPiece*> Pieces;
    };
    FCoreSide Sides[4] = {{FVector::ForwardVector}, {FVector::BackwardVector}, {FVector::RightVector}, {FVector::LeftVector}};
    const FBox Reach = Box.ExpandBy(FVector(Set->FrontReach, Set->FrontReach, 0.0f));
    float FrontsTop = Ground;
    for (const FStandingPiece& Piece : Standing)
    {
        if (!Reach.IsInsideXY(Piece.Box.GetCenter()) || Box.IsInsideXY(Piece.Box.GetCenter()))
        {
            continue;
        }
        const FVector Offset = (Piece.Box.GetCenter() - Box.GetCenter()) / Box.GetExtent();
        FCoreSide& Side = Sides[FMath::Abs(Offset.X) >= FMath::Abs(Offset.Y) ? (Offset.X > 0.0f ? 0 : 1) : (Offset.Y > 0.0f ? 2 : 3)];
        if (!Side.bFronts)
        {
            Side.bFronts = true;
            Side.Storeys.Add(Ground);
        }
        Side.Pieces.Add(&Piece);
        Side.Top = FMath::Max(Side.Top, Piece.Box.Max.Z);
        FrontsTop = FMath::Max(FrontsTop, Piece.Box.Max.Z);
        const float Base = Piece.Box.Min.Z;
        if (Piece.Box.GetSize().Z >= Set->MinStoreyHeight && !Side.Storeys.ContainsByPredicate([&](float Z) { return FMath::Abs(Z - Base) < Set->MinStoreyHeight * 0.5f; }))
        {
            Side.Storeys.Add(Base);
        }
    }
    const bool bToFronts = Damage.bCoreToFronts && FrontsTop > Ground;
    float Cut = Damage.CoreHeight > 0.0f ? Ground + Damage.CoreHeight : Box.Max.Z;
    if (bToFronts)
    {
        Cut = FMath::Min(Cut, FrontsTop + Set->CoreAboveFronts);
    }

    // A roof over a core that came down falls in with it
    if (bRoof && bToFronts)
    {
        Core.SetActorHiddenInGame(true);
        Core.SetActorEnableCollision(false);
        return true;
    }
    const float Inset = bRoof ? 0.0f : FMath::Min(Damage.CoreInset, FMath::Min(Box.GetExtent().X, Box.GetExtent().Y) * 0.8f);
    if (Box.Max.Z <= Cut && (Inset <= 0.0f || FrontsTop <= Ground))
    {
        return false;
    }

    // Pieces above the cut drop onto it and pieces through it are cut down to it
    FVector Location = Frame.GetLocation();
    FVector Scale = Frame.GetScale3D();
    if (Box.Min.Z >= Cut)
    {
        Location.Z -= Box.Min.Z - Cut;
    }
    else if (Box.Max.Z > Cut)
    {
        const float Keep = (Cut - Box.Min.Z) / FMath::Max(Box.Max.Z - Box.Min.Z, 1.0f);
        Scale.Z *= Keep;
        Location.Z = Box.Min.Z - (Box.Min.Z - Location.Z) * Keep;
    }

    // A gutted core pulls back from the sides that have fronts
    FBox Target = Box;
    if (Inset > 0.0f)
    {
        Target.Max.X -= Sides[0].bFronts ? Inset : 0.0f;
        Target.Min.X += Sides[1].bFronts ? Inset : 0.0f;
        Target.Max.Y -= Sides[2].bFronts ? Inset : 0.0f;
        Target.Min.Y += Sides[3].bFronts ? Inset : 0.0f;
        const bool bTurned = FMath::Abs(Frame.GetUnitAxis(EAxis::X).Y) > 0.5f;
        const float KeepX = Target.GetSize().X / FMath::Max(Box.GetSize().X, 1.0f);
        const float KeepY = Target.GetSize().Y / FMath::Max(Box.GetSize().Y, 1.0f);
        Scale.X *= bTurned ? KeepY : KeepX;
        Scale.Y *= bTurned ? KeepX : KeepY;
    }
    AActor* Left = SpawnWalkPiece(Component->GetStaticMesh(), Location, Frame.Rotator(), Scale, nullptr);
    if (Left == nullptr)
    {
        return false;
    }
    UStaticMeshComponent* LeftComponent = CastChecked<AStaticMeshActor>(Left)->GetStaticMeshComponent();
    for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
    {
        LeftComponent->SetMaterial(Slot, Component->GetMaterial(Slot));
    }
    Core.SetActorHiddenInGame(true);
    Core.SetActorEnableCollision(false);
    FBox Kept = Left->GetComponentsBoundingBox();
    Left->AddActorWorldOffset(FVector(Target.GetCenter().X - Kept.GetCenter().X, Target.GetCenter().Y - Kept.GetCenter().Y, 0.0f));
    Kept = Left->GetComponentsBoundingBox();
    if (Inset <= 0.0f && !bToFronts)
    {
        return true;
    }

    // Burnt floors through the gutted storeys, the floor above fallen onto the fronts, and rubble round the foot
    const auto Pick = [&Stream](const TArray<TObjectPtr<UStaticMesh>>& From) -> UStaticMesh*
    {
        return From.Num() ? From[Stream.RandRange(0, From.Num() - 1)].Get() : nullptr;
    };
    const auto LayFloors = [&](const TArray<TObjectPtr<UStaticMesh>>& From, const FVector& Edge, const FVector& Along, float Length, float Z, float Yaw, float Drop)
    {
        if (From.Num() == 0 || From[0] == nullptr)
        {
            return;
        }
        const int32 Count = FMath::Max(1, FMath::CeilToInt(Length / FMath::Max(From[0]->GetBoundingBox().GetSize().Y, 1.0f)));
        for (int32 Slab = 0; Slab < Count; ++Slab)
        {
            UStaticMesh* Mesh = Pick(From);
            if (Mesh == nullptr)
            {
                continue;
            }
            const FBox Bounds = Mesh->GetBoundingBox();
            const FVector At = Edge + Along * ((Slab + 0.5f) * Length / Count - Length * 0.5f);
            const FRotator Rotation = Drop > 0.0f
                ? FRotator(-(Drop + Stream.FRandRange(-4.0f, 6.0f)), Yaw + Stream.FRandRange(-5.0f, 5.0f), Stream.FRandRange(-6.0f, 6.0f))
                : FRotator(0.0f, Yaw, 0.0f);
            const FVector Size(Inset / FMath::Max(Bounds.Max.X, 1.0f), (Length / Count) / FMath::Max(Bounds.GetSize().Y, 1.0f), 1.0f);
            SpawnWalkPiece(Mesh, FVector(At.X, At.Y, Z), Rotation, Size, nullptr);
        }
    };
    const FVector Centre = Kept.GetCenter();
    for (const FCoreSide& Side : Sides)
    {
        if (!Side.bFronts)
        {
            continue;
        }
        const FVector& Out = Side.Out;
        const FVector Along(-Out.Y, Out.X, 0.0f);
        const float Length = 2.0f * (FMath::Abs(Along.X) * Box.GetExtent().X + FMath::Abs(Along.Y) * Box.GetExtent().Y);
        const FVector Edge = Centre + Out * (FMath::Abs(Out.X) * Kept.GetExtent().X + FMath::Abs(Out.Y) * Kept.GetExtent().Y)
            + Along * FVector::DotProduct(Box.GetCenter() - Centre, Along);
        const float Yaw = Out.Rotation().Yaw;
        if (Inset > 0.0f)
        {
            for (const float Z : Side.Storeys)
            {
                if (Z < FMath::Min(Kept.Max.Z, Side.Top) - Set->CoreAboveFronts)
                {
                    LayFloors(Set->FloorMeshes, Edge, Along, Length, Z + 2.0f, Yaw, 0.0f);
                }
            }
            if (bToFronts)
            {
                const float Drop = FMath::Max(FMath::RadiansToDegrees(FMath::Atan2(Kept.Max.Z - (Side.Top - Set->CoreAboveFronts), FMath::Max(Inset, 1.0f))), 0.0f);
                LayFloors(Set->FallenFloorMeshes, Edge, Along, Length, Kept.Max.Z + 6.0f, Yaw, Drop);
            }

            // Fires spread along the gutted room, each in its own stretch so they don't pile on one spot
            float FireWeight = 0.0f;
            for (const FDamageFire& Fire : Damage.Fires)
            {
                FireWeight += (Fire.ActorClass && Fire.Weight > 0.0f) ? Fire.Weight : 0.0f;
            }
            const float Wanted = Damage.FiresPerTenMetres * Length / 1000.0f;
            const int32 FireCount = FireWeight > 0.0f ? FMath::FloorToInt(Wanted) + (Stream.FRand() < FMath::Frac(Wanted) ? 1 : 0) : 0;
            for (int32 FireIndex = 0; FireIndex < FireCount; ++FireIndex)
            {
                float Roll = Stream.FRandRange(0.0f, FireWeight);
                TSubclassOf<AActor> FireClass;
                for (const FDamageFire& Fire : Damage.Fires)
                {
                    if (!Fire.ActorClass || Fire.Weight <= 0.0f)
                    {
                        continue;
                    }
                    FireClass = Fire.ActorClass;
                    Roll -= Fire.Weight;
                    if (Roll <= 0.0f)
                    {
                        break;
                    }
                }
                const float Spread = ((FireIndex + Stream.FRandRange(0.2f, 0.8f)) / FireCount - 0.5f) * Length;
                const FVector At = Edge + Out * Inset * 0.5f + Along * Spread;
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                GetWorld()->SpawnActor<AActor>(FireClass, FVector(At.X, At.Y, Ground), FRotator(0.0f, Stream.FRandRange(0.0f, 360.0f), 0.0f), Params);
            }

            // Ground floor pieces on this side with a door look can open onto the gutted room.
            // The room is only as wide as the piece, so the core has to be behind all of it.
            const float CoreMid = FVector::DotProduct(Centre, Along);
            const float CoreHalf = FMath::Abs(Along.X) * Kept.GetExtent().X + FMath::Abs(Along.Y) * Kept.GetExtent().Y;
            for (const FStandingPiece* Piece : Side.Pieces)
            {
                if (!Piece->Door || !Piece->Actor.IsValid() || Piece->Box.Min.Z - Ground >= Set->GroundTolerance)
                {
                    continue;
                }
                const FVector PieceCentre = Piece->Box.GetCenter();
                const FVector PieceExtent = Piece->Box.GetExtent();
                const float Mid = FVector::DotProduct(PieceCentre, Along);
                const float Half = FMath::Abs(Along.X) * PieceExtent.X + FMath::Abs(Along.Y) * PieceExtent.Y;
                if (Mid - Half < CoreMid - CoreHalf || Mid + Half > CoreMid + CoreHalf)
                {
                    continue;
                }
                const FVector Back = Edge + Along * (Mid - FVector::DotProduct(Edge, Along));
                const float Depth = FVector::DotProduct(PieceCentre - Back, Out) - (FMath::Abs(Out.X) * PieceExtent.X + FMath::Abs(Out.Y) * PieceExtent.Y);
                if (Depth <= 0.0f)
                {
                    continue;
                }
                const FVector Room = Back + Out * Depth * 0.5f;
                FDoorRoom Doorway;
                Doorway.Piece = Piece->Actor;
                Doorway.Look = Piece->Door;
                Doorway.Room = FVector(Room.X, Room.Y, Ground);
                Doorway.Yaw = Yaw;
                Doorway.Back = FVector(Back.X, Back.Y, Ground);
                Doorway.Depth = Depth;
                Doorway.HalfWidth = Half;
                Doorway.Height = Piece->Box.Max.Z - Ground;
                Doorway.WallMaterial = Component->GetMaterial(0);
                Doorways.Add(Doorway);
            }
        }
        for (int32 Pile = 0; Pile < Damage.RubblePerSide; ++Pile)
        {
            if (UStaticMesh* Mesh = Pick(Set->RubbleMeshes))
            {
                const FVector At = Edge + Out * (Inset + Set->RubbleOffset) + Along * Stream.FRandRange(-0.4f, 0.4f) * Length;
                const float Size = Stream.FRandRange(0.8f, 1.2f);
                SpawnWalkPiece(Mesh, FVector(At.X, At.Y, Ground), FRotator(0.0f, Yaw + Stream.FRandRange(-15.0f, 15.0f), 0.0f), FVector(Size, Size, Size * Stream.FRandRange(0.8f, 1.2f)), nullptr);
            }
        }
    }

    // What came down from above lies across the top of the core
    if (bToFronts)
    {
        for (int32 Pile = 0; Pile < Damage.RubblePerSide; ++Pile)
        {
            UStaticMesh* Mesh = Pick(Set->RubbleMeshes);
            UStaticMesh* Slab = Pick(Set->FallenFloorMeshes);
            const FVector At = Centre + FVector(Stream.FRandRange(-0.7f, 0.7f) * Kept.GetExtent().X, Stream.FRandRange(-0.7f, 0.7f) * Kept.GetExtent().Y, 0.0f);
            if (Mesh)
            {
                const float Size = Stream.FRandRange(1.0f, 1.6f);
                SpawnWalkPiece(Mesh, FVector(At.X, At.Y, Kept.Max.Z), FRotator(0.0f, Stream.FRandRange(0.0f, 360.0f), 0.0f), FVector(Size), nullptr);
            }
            if (Slab && Pile % 2 == 0)
            {
                SpawnWalkPiece(Slab, FVector(At.X, At.Y, Kept.Max.Z + 20.0f), FRotator(Stream.FRandRange(-10.0f, 10.0f), Stream.FRandRange(0.0f, 360.0f), Stream.FRandRange(-10.0f, 10.0f)), FVector(1.0f, 0.7f, 1.0f), nullptr);
            }
        }
    }

    // Heaps of what the building was, spread through its inside, each used once before any comes round again
    const int32 Piles = FMath::RoundToInt(Damage.PileDensity * Box.GetSize().X * Box.GetSize().Y / 1000000.0f);
    if (Piles > 0 && Set->PileMeshes.Num() > 0)
    {
        const int32 Columns = FMath::Max(1, FMath::RoundToInt(FMath::Sqrt(Piles * Box.GetSize().X / FMath::Max(Box.GetSize().Y, 1.0f))));
        const int32 Rows = FMath::Max(1, FMath::DivideAndRoundUp(Piles, Columns));
        TArray<TObjectPtr<UStaticMesh>> Bag;
        for (int32 Pile = 0; Pile < Piles; ++Pile)
        {
            if (Bag.Num() == 0)
            {
                Bag = Set->PileMeshes;
                for (int32 Swap = Bag.Num() - 1; Swap > 0; --Swap)
                {
                    Bag.Swap(Swap, Stream.RandRange(0, Swap));
                }
            }
            UStaticMesh* Mesh = Bag.Pop().Get();
            if (Mesh == nullptr)
            {
                continue;
            }
            const FVector2D Cell((Pile % Columns + Stream.FRandRange(0.2f, 0.8f)) / Columns, (Pile / Columns + Stream.FRandRange(0.2f, 0.8f)) / Rows);
            const FVector At(Box.Min.X + Cell.X * Box.GetSize().X, Box.Min.Y + Cell.Y * Box.GetSize().Y, 0.0f);
            const float Floor = Kept.IsInsideXY(At) ? Kept.Max.Z : Ground;
            const float Size = Stream.FRandRange(Set->PileScale.Min, Set->PileScale.Max);
            SpawnWalkPiece(Mesh, FVector(At.X, At.Y, Floor - Set->PileSink), FRotator(0.0f, Stream.FRandRange(0.0f, 360.0f), 0.0f),
                FVector(Size * Stream.FRandRange(0.85f, 1.15f), Size, Size * Stream.FRandRange(0.8f, 1.2f)), nullptr);
        }
    }
    return true;
}

void AProcLevelGenerator::ScatterChunks()
{
    const float CellSize = Map.Catalog->CellSize;
    TMap<const UThemeScatter*, TArray<FVector>> KeepClear;
    TMap<FName, int32> Counts;

    for (const TPair<FIntPoint, TWeakObjectPtr<ULevelStreamingDynamic>>& Pair : CellLevels)
    {
        const ULevel* Level = Pair.Value.IsValid() ? Pair.Value->GetLoadedLevel() : nullptr;
        if (Level == nullptr)
        {
            continue;
        }

        // A chunk's kit is on its sidewalk ends and edge fronts. Chunks with neither have no street to scatter on.
        const UChunkThemeKit* Kit = nullptr;
        for (const AActor* Actor : Level->Actors)
        {
            if (const AChunkWalkEnd* End = Cast<AChunkWalkEnd>(Actor))
            {
                Kit = End->Kit;
            }
            else if (const AChunkEdgeFront* Front = Cast<AChunkEdgeFront>(Actor))
            {
                Kit = Front->Kit;
            }
            if (Kit)
            {
                break;
            }
        }
        if (Kit == nullptr || Kit->Scatter == nullptr)
        {
            continue;
        }
        const UThemeScatter& Scatter = *Kit->Scatter;

        // Spots the mission needs clear, gathered once for each scatter set
        TArray<FVector>* Clear = KeepClear.Find(&Scatter);
        if (Clear == nullptr)
        {
            Clear = &KeepClear.Add(&Scatter);
            for (const TSubclassOf<AActor>& Class : Scatter.KeepClearOf)
            {
                if (Class)
                {
                    for (TActorIterator<AActor> It(GetWorld(), Class); It; ++It)
                    {
                        Clear->Add(It->GetActorLocation());
                    }
                }
            }
        }

        // Each cell gets its own stream, so the same seed scatters the same way
        FRandomStream Stream(HashCombine(GetTypeHash(UsedSeed), GetTypeHash(Pair.Key)));
        const FVector Centre = GetActorLocation() + FVector(Pair.Key.X * CellSize, Pair.Key.Y * CellSize, 0.0f);
        ScatterChunk(*Level, *Kit, Scatter, Stream, Centre, *Clear, Counts);
    }

    for (const TPair<FName, int32>& Count : Counts)
    {
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Scattered %d %s."), Count.Value, *Count.Key.ToString());
    }
}

void AProcLevelGenerator::ScatterChunk(const ULevel& Level, const UChunkThemeKit& Kit, const UThemeScatter& Scatter, FRandomStream& Stream, const FVector& Centre, const TArray<FVector>& Clear, TMap<FName, int32>& Counts) const
{
    const float Half = Map.Catalog->CellSize * 0.5f;
    auto RandomPoint = [&Stream, &Centre, Half]() { return Centre + FVector(Stream.FRandRange(-Half, Half), Stream.FRandRange(-Half, Half), 0.0f); };
    TArray<FVector> Taken;

    // Some of the chunk's streetlights are knocked over, toward the road along their arm or either way along the sidewalk
    if (Kit.Streetlight)
    {
        for (AActor* Actor : Level.Actors)
        {
            AStaticMeshActor* Light = Cast<AStaticMeshActor>(Actor);
            const FDamageLevel* Damage = Light ? DamageAt(Light->GetActorLocation()) : nullptr;
            const float FallChance = Damage ? Damage->FallenLightChance : Scatter.FallenLightChance;
            if (Light == nullptr || Light->GetStaticMeshComponent()->GetStaticMesh() != Kit.Streetlight || Stream.FRand() >= FallChance)
            {
                continue;
            }
            const int32 Way = Stream.RandRange(0, 2);
            const FVector Fall = Way == 0 ? Light->GetActorRightVector() : (Way == 1 ? Light->GetActorForwardVector() : -Light->GetActorForwardVector());
            const FQuat Lean(FVector::CrossProduct(FVector::UpVector, Fall).GetSafeNormal(), FMath::DegreesToRadians(Stream.FRandRange(Scatter.FallenLightMinLean, Scatter.FallenLightMaxLean)));
            if (AActor* Fallen = SpawnWalkPiece(Kit.Streetlight, Light->GetActorLocation(), (Lean * Light->GetActorQuat()).Rotator(), Light->GetActorScale3D(), nullptr))
            {
                Fallen->SetActorEnableCollision(false);
                Light->SetActorHiddenInGame(true);
                Light->SetActorEnableCollision(false);
                ++Counts.FindOrAdd(TEXT("fallen streetlights"));
            }
        }
    }

    // A disaster leaves more wreckage the worse the damage here
    const FDamageLevel* Damage = DamageAt(Centre);
    const float Amount = Damage ? Damage->ScatterScale : 1.0f;

    for (const FScatterGroup& Group : Scatter.Groups)
    {
        if (Group.Meshes.Num() == 0 || Group.Spots.Num() == 0)
        {
            continue;
        }
        const int32 Want = FMath::RoundToInt(Stream.RandRange(Group.MinPerChunk, FMath::Max(Group.MinPerChunk, Group.MaxPerChunk)) * Amount);
        int32 Placed = 0;
        for (int32 Try = 0; Try < Scatter.Tries && Placed < Want; ++Try)
        {
            const TOptional<FScatterSpot> Spot = FindScatterSpot(Kit, Scatter, RandomPoint());
            if (!Spot.IsSet() || !Group.Spots.Contains(Spot->Kind) || !IsSpotFree(Spot->Location, Group.Spacing, Scatter.MarkerClearance, Taken, Clear))
            {
                continue;
            }
            UStaticMesh* Mesh = Group.Meshes[Stream.RandRange(0, Group.Meshes.Num() - 1)];
            const TOptional<FVector> At = Mesh ? PlaceScatterPiece(*Mesh, Group, Scatter, Spot.GetValue(), Stream) : TOptional<FVector>();
            if (At.IsSet())
            {
                Taken.Add(At.GetValue());
                ++Placed;
            }
        }
        Counts.FindOrAdd(Group.Name) += Placed;
    }

    // Bodies go last, so the sitting ones can lean on what's already there
    if (Scatter.LyingBodies.Num() == 0)
    {
        return;
    }
    const int32 Want = FMath::RoundToInt(Stream.RandRange(Scatter.MinBodies, FMath::Max(Scatter.MinBodies, Scatter.MaxBodies)) * Amount);
    int32 Placed = 0;
    for (int32 Try = 0; Try < Scatter.Tries && Placed < Want; ++Try)
    {
        const TOptional<FScatterSpot> Spot = FindScatterSpot(Kit, Scatter, RandomPoint());
        if (!Spot.IsSet() || !Scatter.BodySpots.Contains(Spot->Kind) || !IsSpotFree(Spot->Location, Scatter.BodySpacing, Scatter.MarkerClearance, Taken, Clear))
        {
            continue;
        }
        const TOptional<FVector> At = PlaceBody(Scatter, Spot->Location, Stream);
        if (!At.IsSet())
        {
            continue;
        }
        Taken.Add(At.GetValue());
        ++Placed;

        // Some fell together
        if (Stream.FRand() < Scatter.ClusterChance)
        {
            for (int32 Near = Stream.RandRange(1, 2); Near > 0 && Placed < Want; --Near)
            {
                const FVector Offset = FRotator(0.0f, Stream.FRandRange(-180.0f, 180.0f), 0.0f).Vector() * Stream.FRandRange(Scatter.BodySpacing, Scatter.ClusterRadius);
                const TOptional<FScatterSpot> Beside = FindScatterSpot(Kit, Scatter, At.GetValue() + Offset);
                if (Beside.IsSet() && Scatter.BodySpots.Contains(Beside->Kind) && IsSpotFree(Beside->Location, Scatter.BodySpacing, Scatter.MarkerClearance, Taken, Clear))
                {
                    const TOptional<FVector> Next = PlaceBody(Scatter, Beside->Location, Stream);
                    if (Next.IsSet())
                    {
                        Taken.Add(Next.GetValue());
                        ++Placed;
                    }
                }
            }
        }
    }
    Counts.FindOrAdd(TEXT("bodies")) += Placed;
}

TOptional<AProcLevelGenerator::FScatterSpot> AProcLevelGenerator::FindScatterSpot(const UChunkThemeKit& Kit, const UThemeScatter& Scatter, const FVector& Point) const
{
    const float Floor = GetActorLocation().Z;
    FHitResult Hit;
    // Straight down onto whatever is there. Only the theme's road and sidewalk count.
    if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(Point.X, Point.Y, Floor + Scatter.TraceHeight), FVector(Point.X, Point.Y, Floor - Kit.SidewalkHeight), ECC_Visibility) || Hit.GetComponent() == nullptr)
    {
        return {};
    }
    const UMaterialInterface* Surface = Hit.GetComponent()->GetMaterial(0);
    const float Height = Hit.ImpactPoint.Z - Floor;
    bool bRoad = false;
    if (Kit.RoadMaterial && Surface == Kit.RoadMaterial && FMath::Abs(Height) < Kit.SidewalkHeight * 0.5f)
    {
        bRoad = true;
    }
    else if (!(Kit.SidewalkMaterial && Surface == Kit.SidewalkMaterial && Height > Kit.SidewalkHeight * 0.5f && Height < Kit.SidewalkHeight * 2.0f))
    {
        return {};
    }

    FScatterSpot Spot;
    Spot.Location = Hit.ImpactPoint;
    // A road spot looks for a curb at half its height, a sidewalk spot for a wall above the street clutter. Cells only turn in quarters, so the world axes are the chunk's.
    const FVector From = Spot.Location + FVector::UpVector * (bRoad ? Kit.SidewalkHeight * 0.5f : Scatter.WallProbeHeight);
    for (const FVector& Dir : { FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector })
    {
        FHitResult Side;
        if (GetWorld()->LineTraceSingleByChannel(Side, From, From + Dir * Scatter.EdgeReach, ECC_Visibility) && (Spot.Edge.IsZero() || Side.Distance < Spot.EdgeDistance))
        {
            Spot.Edge = Dir;
            Spot.EdgeDistance = Side.Distance;
        }
    }
    const bool bOpen = Spot.Edge.IsZero();
    Spot.Kind = bRoad ? (bOpen ? EScatterSpot::Road : EScatterSpot::Curb) : (bOpen ? EScatterSpot::Sidewalk : EScatterSpot::WallFoot);
    return Spot;
}

bool AProcLevelGenerator::IsSpotFree(const FVector& Location, float Spacing, float Clearance, const TArray<FVector>& Taken, const TArray<FVector>& Clear) const
{
    for (const FVector& Other : Taken)
    {
        if (FVector::DistSquared2D(Location, Other) < FMath::Square(Spacing))
        {
            return false;
        }
    }
    for (const FVector& Keep : Clear)
    {
        if (FVector::DistSquared2D(Location, Keep) < FMath::Square(Clearance))
        {
            return false;
        }
    }
    return true;
}

TOptional<FVector> AProcLevelGenerator::PlaceScatterPiece(UStaticMesh& Mesh, const FScatterGroup& Group, const UThemeScatter& Scatter, const FScatterSpot& Spot, FRandomStream& Stream) const
{
    // Anything that cuts the navmesh needs a curb or wall at its back, or it could close the street off any way
    const bool bOpen = Spot.Edge.IsZero();
    if (Group.bBlocksPath && bOpen)
    {
        return {};
    }

    const float Scale = Stream.FRandRange(Group.MinScale, FMath::Max(Group.MinScale, Group.MaxScale));
    const FBox Bounds = Mesh.GetBoundingBox();
    const float Yaw = bOpen ? Stream.FRandRange(-180.0f, 180.0f) : Spot.Edge.Rotation().Yaw + Stream.FRandRange(-Group.MaxTurn, Group.MaxTurn);
    const FRotator Rotation(Stream.FRandRange(-Group.MaxTilt, Group.MaxTilt), Yaw, Stream.FRandRange(-Group.MaxTilt, Group.MaxTilt));

    // Up against the curb or wall, a gap short of it, with its bottom on the ground
    FVector Location = Spot.Location;
    if (!bOpen)
    {
        Location += Spot.Edge * (Spot.EdgeDistance - Bounds.Max.X * Scale - Scatter.EdgeGap);
    }
    const float* Rest = Group.RestHeights.Find(&Mesh);
    const float RestHeight = Rest ? *Rest * Scale : 0.0f;
    Location.Z += -Bounds.Min.Z * Scale - RestHeight - Group.Sink;

    // Clear of walls, pillars and everything scattered before it, tested from a little off the ground up.
    // What hangs below the rest height is in the ground, so the test starts above it.
    FVector Extent = Bounds.GetExtent() * Scale * Scatter.OverlapShrink;
    const float Lift = (FMath::Min(Scatter.GroundClearance, Extent.Z) + FMath::Min(RestHeight, Extent.Z)) * 0.5f;
    Extent.Z -= Lift;
    const FVector BoxCentre = Location + Rotation.RotateVector(Bounds.GetCenter() * Scale) + FVector::UpVector * Lift;
    if (GetWorld()->OverlapAnyTestByObjectType(BoxCentre, Rotation.Quaternion(), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), FCollisionShape::MakeBox(Extent)))
    {
        return {};
    }

    // A blocking piece leaves the road its clear lane, from its far side across to whatever stands opposite
    if (Group.bBlocksPath)
    {
        const FVector Far = Location + Spot.Edge * Bounds.Min.X * Scale + FVector::UpVector * Scatter.LaneProbeHeight;
        FHitResult Across;
        if (GetWorld()->LineTraceSingleByChannel(Across, Far, Far - Spot.Edge * Scatter.ClearLane, ECC_Visibility))
        {
            return {};
        }
    }

    AActor* Piece = SpawnWalkPiece(&Mesh, Location, Rotation, FVector(Scale), nullptr);
    if (Piece == nullptr)
    {
        return {};
    }
    if (!Group.bBlocksPath)
    {
        // Small pieces let pawns through and stay out of the navmesh, but still stop shots and traces
        UStaticMeshComponent* Component = CastChecked<AStaticMeshActor>(Piece)->GetStaticMeshComponent();
        Component->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        Component->SetCanEverAffectNavigation(false);
    }
    return Location;
}

TOptional<FVector> AProcLevelGenerator::PlaceBody(const UThemeScatter& Scatter, const FVector& Location, FRandomStream& Stream) const
{
    FVector At = Location;
    FVector Facing = FRotator(0.0f, Stream.FRandRange(-180.0f, 180.0f), 0.0f).Vector();
    const TArray<TObjectPtr<UStaticMesh>>* Bodies = &Scatter.LyingBodies;

    // A sitting body needs a wall, wreck or pile close behind it, and sits with its back to the nearest one. Otherwise it lies down.
    if (Scatter.SittingBodies.Num() > 0 && Stream.FRand() < Scatter.SitChance)
    {
        const FVector From = Location + FVector::UpVector * Scatter.LeanProbeHeight;
        TOptional<FHitResult> Back;
        for (int32 Step = 0; Step < 8; ++Step)
        {
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByChannel(Hit, From, From + FRotator(0.0f, Step * 45.0f, 0.0f).Vector() * Scatter.LeanReach, ECC_Visibility)
                && (!Back.IsSet() || Hit.Distance < Back->Distance))
            {
                Back = Hit;
            }
        }
        if (Back.IsSet())
        {
            const FVector Out = FVector(Back->ImpactNormal.X, Back->ImpactNormal.Y, 0.0f).GetSafeNormal();
            if (!Out.IsZero())
            {
                Facing = Out;
                At = FVector(Back->ImpactPoint.X, Back->ImpactPoint.Y, Location.Z) + Out * Scatter.SitBack;
                Bodies = &Scatter.SittingBodies;
            }
        }
    }

    UStaticMesh* Mesh = (*Bodies)[Stream.RandRange(0, Bodies->Num() - 1)];
    AActor* Body = Mesh ? SpawnWalkPiece(Mesh, At, FRotator(0.0f, Facing.Rotation().Yaw + Scatter.BodyMeshYaw, 0.0f), FVector::OneVector, nullptr) : nullptr;
    if (Body == nullptr)
    {
        return {};
    }
    UStaticMeshComponent* Component = CastChecked<AStaticMeshActor>(Body)->GetStaticMeshComponent();
    if (Scatter.BodyMaterial)
    {
        for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
        {
            Component->SetMaterial(Slot, Scatter.BodyMaterial);
        }
    }
    // Out of everyone's way and out of the navmesh
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCanEverAffectNavigation(false);
    return At;
}

AChunkSideStub* AProcLevelGenerator::FindSideStub(const FIntPoint& Cell, int32 WorldSide) const
{
    const TWeakObjectPtr<ULevelStreamingDynamic>* Streaming = CellLevels.Find(Cell);
    const ULevel* Level = (Streaming && Streaming->IsValid()) ? (*Streaming)->GetLoadedLevel() : nullptr;
    if (Level == nullptr)
    {
        return nullptr;
    }

    // Turning a chunk moves each side one step clockwise, so undo its turns to get the side as it was built
    const int32 LocalSide = (WorldSide - CellTurns.FindRef(Cell) % 4 + 4) % 4;
    for (AActor* Actor : Level->Actors)
    {
        AChunkSideStub* Stub = Cast<AChunkSideStub>(Actor);
        if (Stub && static_cast<int32>(Stub->Side) == LocalSide)
        {
            return Stub;
        }
    }
    return nullptr;
}

void AProcLevelGenerator::FacePlayerAlongStart()
{
    // The start cell has one way out. Face the player down it, so they start looking along the street.
    const FCell* Start = Cells.Find(FIntPoint(0, 0));
    if (Start == nullptr)
    {
        return;
    }

    int32 OpenSide = INDEX_NONE;
    for (int32 Side = 0; Side < 4; ++Side)
    {
        if ((Start->OpenMask & (1 << Side)) != 0)
        {
            OpenSide = Side;
            break;
        }
    }
    if (OpenSide == INDEX_NONE)
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: The start cell has no open side. Player facing left as is."));
        return;
    }

    // North is +X at yaw 0, and each side after it is a quarter turn clockwise
    const FRotator Facing(0.0f, OpenSide * 90.0f, 0.0f);

    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController* PlayerController = It->Get();
        if (PlayerController == nullptr)
        {
            continue;
        }

        PlayerController->SetControlRotation(Facing);
        if (APawn* Pawn = PlayerController->GetPawn())
        {
            Pawn->SetActorRotation(Facing);
        }
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Player faces yaw %.0f, down the start street."), Facing.Yaw);
}


void AProcLevelGenerator::FitKillVolume()
{
    if (KillVolume == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No Kill Volume set. A player who falls off the level won't die."));
        return;
    }

    const FVector2D Size = FitVolumeToLayout(KillVolume, Map.KillVolumeMargin);
    if (!Size.IsZero())
    {
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Kill Volume fitted to %.0f x %.0f m under the level."), Size.X / 100.0f, Size.Y / 100.0f);
    }
}

void AProcLevelGenerator::FitNavBounds()
{
    if (NavBoundsVolume == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No Nav Bounds Volume set. Only chunks with their own nav bounds get a navmesh."));
        return;
    }

    const FVector2D Size = FitVolumeToLayout(NavBoundsVolume, Map.NavBoundsMargin);
    if (Size.IsZero())
    {
        return;
    }

    // Tell the navigation system the area changed, so the navmesh is built over all of it
    if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
    {
        NavSys->OnNavigationBoundsUpdated(NavBoundsVolume);
    }

    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Nav bounds fitted to %.0f x %.0f m over the level."), Size.X / 100.0f, Size.Y / 100.0f);
}

FVector2D AProcLevelGenerator::FitVolumeToLayout(AVolume* Volume, float Margin) const
{
    // The outermost cells, border included
    FIntPoint Min(MAX_int32, MAX_int32);
    FIntPoint Max(MIN_int32, MIN_int32);
    for (const TPair<FIntPoint, FCell>& Pair : Cells)
    {
        Min = Min.ComponentMin(Pair.Key);
        Max = Max.ComponentMax(Pair.Key);
    }

    // From cell centres out to the chunks' outer edges, plus the margin
    const float CellSize = Map.Catalog->CellSize;
    const float Reach = CellSize * 0.5f + Margin;
    const FVector Origin = GetActorLocation();
    const FVector2D Low(Origin.X + Min.X * CellSize - Reach, Origin.Y + Min.Y * CellSize - Reach);
    const FVector2D High(Origin.X + Max.X * CellSize + Reach, Origin.Y + Max.Y * CellSize + Reach);

    // The volume's size at scale 1, worked out from its current bounds, so any brush shape works
    FVector BoundsOrigin;
    FVector BoundsExtent;
    Volume->GetActorBounds(false, BoundsOrigin, BoundsExtent);
    const FVector Scale = Volume->GetActorScale3D();
    if (FMath::IsNearlyZero(Scale.X) || FMath::IsNearlyZero(Scale.Y) || FMath::IsNearlyZero(BoundsExtent.X) || FMath::IsNearlyZero(BoundsExtent.Y))
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: %s has no size. Left as is."), *Volume->GetName());
        return FVector2D::ZeroVector;
    }
    const FVector2D BaseExtent(BoundsExtent.X / Scale.X, BoundsExtent.Y / Scale.Y);

    const FVector2D Centre = (Low + High) * 0.5f;
    const FVector2D HalfSize = (High - Low) * 0.5f;

    // Volumes are placed as static. Let this one move for the fit.
    Volume->GetRootComponent()->SetMobility(EComponentMobility::Movable);
    Volume->SetActorScale3D(FVector(HalfSize.X / BaseExtent.X, HalfSize.Y / BaseExtent.Y, Scale.Z));
    Volume->SetActorLocation(FVector(Centre.X, Centre.Y, Volume->GetActorLocation().Z));

    return HalfSize * 2.0f;
}

void AProcLevelGenerator::CheckNavigation()
{
    const float Waited = GetWorld()->GetTimeSeconds() - NavWaitStart;

    // Only true if the navmesh really finished, not if we gave up waiting
    bool bNavFinished = false;

    if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
    {
        const bool bBuilding = NavSys->IsNavigationBuildInProgress();
        const bool bDirty = NavSys->HasDirtyAreasQueued();

        if (bBuilding || bDirty)
        {
            UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Nav wait %.1fs. Building %d, Dirty %d, Tasks remaining %d, running %d."),
                Waited, bBuilding ? 1 : 0, bDirty ? 1 : 0,
                NavSys->GetNumRemainingBuildTasks(), NavSys->GetNumRunningBuildTasks());

            if (Waited < Map.MaxNavWait)
            {
                return;
            }
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Navmesh still not done after %.1fs. Starting anyway."), Waited);
        }
        else
        {
            bNavFinished = true;
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No navigation system. Starting without a navmesh."));
    }

    GetWorldTimerManager().ClearTimer(NavTimer);
    bLevelReady = true;

    if (bNavFinished)
    {
        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Navmesh built in %.1fs. Level ready."), Waited);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Level ready without a finished navmesh after %.1fs. Enemies may not move at first."), Waited);
    }

    if (ARavenGameMode* GameMode = GetWorld()->GetAuthGameMode<ARavenGameMode>())
    {
        GameMode->StartMission();
    }

    OnLevelReady.Broadcast();
}