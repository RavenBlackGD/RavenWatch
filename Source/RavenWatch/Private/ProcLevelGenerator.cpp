// Fill out your copyright notice in the Description page of Project Settings.


#include "ProcLevelGenerator.h"
#include "RavenGameMode.h"
#include "LevelGenPreset.h"
#include "MissionMarker.h"
#include "CodeGameInstance.h"
#include "MissionDefinition.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Volume.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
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

    // Steps along the streets from the start. Filler and border cells aren't on the streets, so they count straight grid steps.
    int32 CellsFromStart(const FIntPoint& Key, int32 DistanceFromStart)
    {
        return DistanceFromStart != INDEX_NONE ? DistanceFromStart : FMath::Abs(Key.X) + FMath::Abs(Key.Y);
    }
}

AProcLevelGenerator::AProcLevelGenerator()
{
    PrimaryActorTick.bCanEverTick = false;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

    // Settings defaults live in FLevelGenSettings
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
    // The mission picked in the selector wins, then the game mode's preset, then this actor's own Settings
    Active = Settings;
    FString SettingsSource = TEXT("the generator's own Settings");

    const ARavenGameMode* GameMode = GetWorld()->GetAuthGameMode<ARavenGameMode>();
    const UCodeGameInstance* GameInstance = GetGameInstance<UCodeGameInstance>();
    const UMissionDefinition* Mission = GameInstance ? GameInstance->GetCurrentMission() : nullptr;

    // Only use the mission if this level is running its game mode, so a leftover mission never builds the wrong map
    if (Mission != nullptr && (GameMode == nullptr || Mission->GameMode.Get() != GameMode->GetClass()))
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Mission %s is for a different game mode. Ignoring it."), *Mission->GetName());
        Mission = nullptr;
    }

    if (Mission != nullptr && Mission->LevelPreset != nullptr)
    {
        Active = Mission->LevelPreset->Settings;
        SettingsSource = FString::Printf(TEXT("preset %s from mission %s"), *Mission->LevelPreset->GetName(), *Mission->GetName());
    }
    else if (GameMode != nullptr && GameMode->GetDefaultLevelPreset() != nullptr)
    {
        const ULevelGenPreset* Preset = GameMode->GetDefaultLevelPreset();
        Active = Preset->Settings;
        SettingsSource = FString::Printf(TEXT("preset %s on game mode %s"), *Preset->GetName(), *GameMode->GetClass()->GetName());
    }

    // A mission's fixed seed always builds the same level for that mission
    if (Mission != nullptr && Mission->FixedSeed != 0)
    {
        Active.Seed = Mission->FixedSeed;
        SettingsSource += FString::Printf(TEXT(", fixed seed %d"), Mission->FixedSeed);
    }
    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Using %s."), *SettingsSource);

    if (Active.Catalog == nullptr || Active.Catalog->Chunks.Num() == 0)
    {
        UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: No chunk catalog set. Nothing will load."));
        return;
    }

    if (!FilterChunks())
    {
        return;
    }


    UsedSeed = Active.Seed != 0 ? Active.Seed : FMath::RandRange(1, MAX_int32 - 1);
    FRandomStream Stream(UsedSeed);

    TArray<FPlacement> Placements;
    bool bBuilt = false;
    for (int32 Attempt = 0; Attempt < Active.MaxAttempts && !bBuilt; ++Attempt)
    {
        // A layout is kept only if every cell gets a chunk and the chunks have enough markers for the spawn rules
        bBuilt = BuildLayout(Stream) && PickChunks(Stream, Placements) && SpawnRulesFit(Placements);
    }

    if (!bBuilt)
    {
        UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: Seed %d gave no usable layout in %d tries. Either the catalog can't fill it, or the spawn rules need more markers than the chunks have. If chunk markers changed, press Refresh Marker Counts on the catalog."), UsedSeed, Active.MaxAttempts);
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

    // Loads now, or one at a time in reveal mode. FinishLoading starts the navmesh wait when the last one is in.
    LoadChunks(Placements);
}

bool AProcLevelGenerator::FilterChunks()
{
    UsableChunks.Reset();
    int32 Starts = 0;
    int32 Exits = 0;
    int32 Streets = 0;

    for (int32 Index = 0; Index < Active.Catalog->Chunks.Num(); ++Index)
    {
        const FLevelChunk& Chunk = Active.Catalog->Chunks[Index];

        // Switched off or missing its map
        if (Chunk.Weight <= 0.0f || Chunk.Level.IsNull())
        {
            continue;
        }

        // Any theme fits when the mission names none
        if (!Active.Themes.IsEmpty() && !Chunk.ThemeTags.HasAny(Active.Themes))
        {
            continue;
        }

        // A chunk with no Mission Tags fits every mission
        if (!Chunk.MissionTags.IsEmpty() && !Chunk.MissionTags.HasAny(Active.MissionTags))
        {
            continue;
        }

        // An empty list means every layout
        if (Chunk.AllowedLayouts.Num() > 0 && !Chunk.AllowedLayouts.Contains(Active.LayoutType))
        {
            continue;
        }

        UsableChunks.Add(Index);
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
        UsableChunks.Num(), Active.Catalog->Chunks.Num(), Starts, Exits, Streets);

    if (Starts == 0 || Exits == 0 || Streets == 0)
    {
        UE_LOG(LogTemp, Error, TEXT("ProcLevelGenerator: Every level needs a Start, an Exit and Street chunks that fit the mission's tags, theme and layout. Nothing will load."));
        return false;
    }

    // Every objective the mission needs must have a chunk that provides it
    for (const FGameplayTag& Objective : Active.RequiredObjectives)
    {
        const bool bProvided = UsableChunks.ContainsByPredicate([&](int32 Index)
            {
                const FLevelChunk& Chunk = Active.Catalog->Chunks[Index];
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
    Cells.Reset();
    PlazaCentre.Reset();

    bool bBuilt = false;
    switch (Active.LayoutType)
    {
    case ELevelLayoutType::Grid:
        bBuilt = BuildGrid(Stream);
        break;

    case ELevelLayoutType::Plaza:
        bBuilt = BuildPlaza(Stream);
        break;

    case ELevelLayoutType::Linear:
    default:
        bBuilt = BuildLinear(Stream);
        break;
    }

    if (!bBuilt)
    {
        return false;
    }

    AddLoops(Stream);
    MeasureDistances();

    if (Active.bAddFillerAndBorder)
    {
        AddFillerAndBorder();
    }

    // Last, so Interior and Edge rules can see the border
    return AssignObjectives(Stream);
}

bool AProcLevelGenerator::BuildLinear(FRandomStream& Stream)
{
    const FIntPoint StartCell(0, 0);
    Cells.Add(StartCell);

    // Main path from start to exit
    TArray<FIntPoint> MainPath;
    if (!GrowPath(Stream, StartCell, Active.MainPathLength - 1, MainPath))
    {
        return false;
    }
    Cells.FindChecked(StartCell).Role = EChunkRole::Start;
    Cells.FindChecked(MainPath.Last()).Role = EChunkRole::Exit;

    // Side streets off the middle of the main path, never the start or exit, so both stay dead ends
    const int32 LastMiddle = MainPath.Num() - 2;
    for (int32 Branch = 0; Branch < Active.BranchCount && LastMiddle >= 0; ++Branch)
    {
        const FIntPoint Root = MainPath[Stream.RandRange(0, LastMiddle)];
        const int32 Length = Stream.RandRange(Active.BranchLengthMin, FMath::Max(Active.BranchLengthMin, Active.BranchLengthMax));

        // A boxed-in branch just stops short
        TArray<FIntPoint> BranchCells;
        GrowPath(Stream, Root, Length, BranchCells);
    }

    return true;
}

bool AProcLevelGenerator::BuildGrid(FRandomStream& Stream)
{
    const int32 Width = FMath::Max(2, Active.GridWidth);
    const int32 Height = FMath::Max(2, Active.GridHeight);
    const FIntPoint StartCell(0, 0);

    // Some cells are left out as closed blocks, which makes city blocks. The start is never left out.
    TSet<FIntPoint> Open;
    for (int32 X = 0; X < Width; ++X)
    {
        for (int32 Y = 0; Y < Height; ++Y)
        {
            const FIntPoint Cell(X, Y);
            if (Cell == StartCell || Stream.FRand() >= Active.FillChance)
            {
                Open.Add(Cell);
            }
        }
    }

    // Carve the streets: wander to an unvisited neighbour, back up when stuck, so every street can be reached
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
    const int32 MinStreets = FMath::Max(2, FMath::CeilToInt(Width * Height * Active.MinStreetShare));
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

bool AProcLevelGenerator::BuildPlaza(FRandomStream& Stream)
{
    const int32 LaneMin = FMath::Max(1, Active.LaneLengthMin);
    const int32 LaneMax = FMath::Max(LaneMin, Active.LaneLengthMax);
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
    for (int32 Branch = 0; Branch < Active.BranchCount && LaneCells.Num() > 0; ++Branch)
    {
        const FIntPoint Root = LaneCells[Stream.RandRange(0, LaneCells.Num() - 1)];
        const int32 Length = Stream.RandRange(Active.BranchLengthMin, FMath::Max(Active.BranchLengthMin, Active.BranchLengthMax));
        TArray<FIntPoint> BranchCells;
        GrowPath(Stream, Root, Length, BranchCells);
    }

    return true;
}

void AProcLevelGenerator::AddLoops(FRandomStream& Stream)
{
    // Join some neighbouring street cells that aren't joined yet, so there are loops
    if (Active.LoopChance <= 0.0f)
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
            if (Stream.FRand() < Active.LoopChance)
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
    // Only add what the mission has chunks for, so a missing set is skipped instead of failing the level
    bool bHasFiller = false;
    bool bHasBorder = false;
    bool bHasCorner = false;
    for (const int32 Index : UsableChunks)
    {
        const EChunkRole ChunkRole = Active.Catalog->Chunks[Index].Role;
        bHasFiller |= ChunkRole == EChunkRole::Filler;
        bHasBorder |= ChunkRole == EChunkRole::Border;
        bHasCorner |= ChunkRole == EChunkRole::BorderCorner;
    }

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
                    Cells.Add(Cell).Role = EChunkRole::Filler;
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
            }
        }
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: No Border and Border Corner chunks fit this mission. No outer ring."));
    }
}

bool AProcLevelGenerator::AssignObjectives(FRandomStream& Stream)
{
    ObjectiveCells.Reset();
    if (Active.RequiredObjectives.IsEmpty())
    {
        return true;
    }

    TArray<FIntPoint> Keys;
    Cells.GetKeys(Keys);
    SortCells(Keys);

    TArray<int32> NoUses;
    NoUses.Init(0, Active.Catalog->Chunks.Num());
    TArray<int32, TInlineAllocator<4>> Fits;

    for (const FGameplayTag& Objective : Active.RequiredObjectives)
    {
        // Street cells where a chunk providing this objective fits its open sides and placement rules
        TArray<FIntPoint> Spots;
        for (const FIntPoint& Key : Keys)
        {
            const FCell& Cell = Cells.FindChecked(Key);
            if (Cell.Role != EChunkRole::Normal)
            {
                continue;
            }

            FCell AsObjective = Cell;
            AsObjective.Role = EChunkRole::Objective;
            for (const int32 Index : UsableChunks)
            {
                const FLevelChunk& Chunk = Active.Catalog->Chunks[Index];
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

        // The Plaza layout's centre is the objective's home when it fits
        const FIntPoint Chosen = (PlazaCentre.IsSet() && Spots.Contains(PlazaCentre.GetValue()))
            ? PlazaCentre.GetValue()
            : Spots[Stream.RandRange(0, Spots.Num() - 1)];

        Cells.FindChecked(Chosen).Role = EChunkRole::Objective;
        ObjectiveCells.Add(Chosen, Objective);
    }

    return true;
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
        UseCounts.Init(0, Active.Catalog->Chunks.Num());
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
        for (const int32 Index : UsableChunks)
        {
            const FLevelChunk& Chunk = Active.Catalog->Chunks[Index];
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

        TArray<FOption> Options;
        TArray<int32, TInlineAllocator<4>> Fits;
        for (const int32 Index : UsableChunks)
        {
            if (!ChunkAllowedAt(Index, Key, Cell, UseCounts))
            {
                continue;
            }

            const FLevelChunk& Chunk = Active.Catalog->Chunks[Index];
            FitTurns(Chunk, Cell.OpenMask, Fits);

            // Split the weight so a symmetric chunk isn't picked more just because more turns fit.
            // Each earlier use in this level multiplies it by the Repeat Penalty.
            const float Repeat = FMath::Pow(Active.RepeatPenalty, static_cast<float>(UseCounts[Index]));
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
        if (Active.bAvoidSameNeighbour && Options.ContainsByPredicate([](const FOption& Option) { return !Option.bSameAsNeighbour; }))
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
        const FLevelChunk& Chunk = Active.Catalog->Chunks[ChunkIndex];

        if (Chunk.Role != Cell.Role)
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

        if (CellsFromStart(Key, Cell.DistanceFromStart) < Chunk.MinCellsFromStart)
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
    // Instant: load them all now so the player has ground under them straight away
    if (Active.RevealStepTime <= 0.0f)
    {
        for (const FPlacement& Placement : Placements)
        {
            LoadChunk(Placement);
        }
        UGameplayStatics::FlushLevelStreaming(this);
        FinishLoading();
        return;
    }

    // Reveal: streets spread out from the start, then the filler blocks, then the border closes in
    auto RevealKey = [this](const FPlacement& Placement)
        {
            const FCell& Cell = Cells.FindChecked(Placement.Cell);
            const bool bBorder = Cell.Role == EChunkRole::Border || Cell.Role == EChunkRole::BorderCorner;
            const int32 Group = bBorder ? 2 : (Cell.Role == EChunkRole::Filler ? 1 : 0);
            const int32 Distance = Group == 0 ? Cell.DistanceFromStart : FMath::Abs(Placement.Cell.X) + FMath::Abs(Placement.Cell.Y);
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
        PendingPlacements.Num(), Active.RevealStepTime, Active.RevealStartDelay);

    // The timer is set first so the first call can clear it if that was the only chunk
    GetWorldTimerManager().SetTimer(RevealTimer, this, &AProcLevelGenerator::RevealNextChunk, Active.RevealStepTime, true, Active.RevealStartDelay);

    // The start chunk loads now so the player has ground under them
    RevealNextChunk();
}

void AProcLevelGenerator::LoadChunk(const FPlacement& Placement)
{
    const FLevelChunk& Chunk = Active.Catalog->Chunks[Placement.Chunk];
    const float CellSize = Active.Catalog->CellSize;
    const FVector Location = GetActorLocation() + FVector(Placement.Cell.X * CellSize, Placement.Cell.Y * CellSize, 0.0f);
    const FRotator Rotation(0.0f, Placement.Turns * 90.0f, 0.0f);

    bool bLoaded = false;
    ULevelStreamingDynamic* Streaming = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, Chunk.Level, Location, Rotation, bLoaded);
    if (bLoaded && Streaming)
    {
        LoadedChunks.Add(Streaming);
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
    UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Seed %d, %d chunks loaded."), UsedSeed, LoadedChunks.Num());

    // Every chunk's markers exist now. Place the mission's actors before the mission counts them.
    ApplySpawnRules();

    NavWaitStart = GetWorld()->GetTimeSeconds();
    GetWorldTimerManager().SetTimer(NavTimer, this, &AProcLevelGenerator::CheckNavigation, Active.NavCheckInterval, true);
}

bool AProcLevelGenerator::SpawnRulesFit(const TArray<FPlacement>& Placements) const
{
    if (Active.SpawnRules.Num() == 0)
    {
        return true;
    }

    // Markers each cell has left, from the catalog's counts for the chunk placed there
    TMap<FIntPoint, TMap<FGameplayTag, int32>> Left;
    for (const FPlacement& Placement : Placements)
    {
        Left.Add(Placement.Cell, Active.Catalog->Chunks[Placement.Chunk].MarkerCounts);
    }

    // Same filters as ApplySpawnRules. Each rule holds back its Count Min so later rules can't count those markers.
    for (const FMissionSpawnRule& Rule : Active.SpawnRules)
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
            const int32 Distance = CellsFromStart(Pair.Key, Cell.DistanceFromStart);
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
            UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Layout thrown out. Spawn rule %s needs %d on %s, only %d fit."),
                *Rule.ActorClass->GetName(), Rule.CountMin, *Rule.MarkerTag.ToString(), Rule.CountMin - Needed);
            return false;
        }
    }

    return true;
}

void AProcLevelGenerator::ApplySpawnRules()
{
    if (Active.SpawnRules.Num() == 0)
    {
        return;
    }

    // Its own stream, so the same seed gives the same spawns however many layouts were tried
    FRandomStream Stream(UsedSeed + 1);
    const FVector Origin = GetActorLocation();
    const float CellSize = Active.Catalog->CellSize;

    // A marker one rule used is never used again
    TSet<const AMissionMarker*> UsedMarkers;

    for (const FMissionSpawnRule& Rule : Active.SpawnRules)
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
            const FCell* Cell = Cells.Find(Key);
            if (Cell == nullptr)
            {
                continue;
            }

            const int32 Distance = CellsFromStart(Key, Cell->DistanceFromStart);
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

            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
            AActor* Spawned = GetWorld()->SpawnActor<AActor>(Rule.ActorClass, Location, FRotator(0.0f, Yaw, 0.0f), Params);
            if (Spawned == nullptr)
            {
                continue;
            }

            // AI placed by code doesn't get its controller unless asked
            if (APawn* Pawn = Cast<APawn>(Spawned))
            {
                if (Pawn->GetController() == nullptr)
                {
                    Pawn->SpawnDefaultController();
                }
            }

            SpawnedActors.Add(Spawned);
            UsedMarkers.Add(Spot.Key);
            ++InCell;
            ++Placed;
        }

        UE_LOG(LogTemp, Log, TEXT("ProcLevelGenerator: Spawn rule %s on %s placed %d (wanted %d, %d markers in range)."),
            *Rule.ActorClass->GetName(), *Rule.MarkerTag.ToString(), Placed, Wanted, Spots.Num());

        if (Placed < Rule.CountMin)
        {
            UE_LOG(LogTemp, Warning, TEXT("ProcLevelGenerator: Spawn rule %s placed %d, fewer than its Count Min %d. Not enough %s markers in range."),
                *Rule.ActorClass->GetName(), Placed, Rule.CountMin, *Rule.MarkerTag.ToString());
        }
    }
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

    const FVector2D Size = FitVolumeToLayout(KillVolume, KillVolumeMargin);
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

    const FVector2D Size = FitVolumeToLayout(NavBoundsVolume, NavBoundsMargin);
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
    const float CellSize = Active.Catalog->CellSize;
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

            if (Waited < Active.MaxNavWait)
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