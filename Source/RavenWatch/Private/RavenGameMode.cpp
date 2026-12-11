// Fill out your copyright notice in the Description page of Project Settings.

#include "RavenGameMode.h"
#include "BaseEnemy.h"
#include "BaseEnemyController.h"
#include "Components/CapsuleComponent.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "TimerManager.h"
#include "BasePlayer.h"
#include "BaseSpawner.h"
#include "HealthComponent.h"
#include "Survivor.h"
#include "Shelter.h"
#include "ProcLevelGenerator.h"
#include "MissionMarker.h"
#include "WBP_EndResults.h"
#include "WBP_Dispatcher.h"
#include "DisasterDamage.h"
#include "NameGenerator.h"
#include "ChainGate.h"
#include "ExitZone.h"
#include "HazardZone.h"
#include "CodeGameInstance.h"
#include "MissionDefinition.h"
#include "Blueprint/UserWidget.h"
#include "Components/AudioComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

ARavenGameMode::ARavenGameMode()
{
    EndRule = EMissionEndRule::ClearEnemies;
    bEndsChain = false;
    MinSurvivorsSaved = 1;
    bEnemiesHuntSurvivors = false;
    TotalSurvivors = 0;
    SurvivorsSaved = 0;
    SurvivorsLost = 0;
    TotalHazards = 0;
    HazardsCleared = 0;
    bAmbushSurvivors = false;
    AmbushEnemyClass = nullptr;
    AmbushChance = 1.0f;
    AmbushCountMin = 1;
    AmbushCountMax = 2;
    AmbushDelay = 1.5f;
    AmbushSpawnDistance = 1500.0f;
    ObjectiveEnemiesFormat = NSLOCTEXT("Objective", "Enemies", "Enemies remaining: {Remaining}");
    ObjectiveRescueFormat = NSLOCTEXT("Objective", "Rescue", "Survivors rescued: {Saved} / {Total}");
    ObjectiveLostFormat = NSLOCTEXT("Objective", "Lost", "Lost: {Lost}");
    SurvivorLostAlertFormat = NSLOCTEXT("Objective", "SurvivorLost", "A survivor was killed!   {Left} left to save");
    ObjectiveShelterStartFormat = NSLOCTEXT("Objective", "ShelterStart", "Hold E at the build site to begin the shelter");
    ObjectiveWaveIncomingFormat = NSLOCTEXT("Objective", "WaveIncoming", "Wave {Wave} of {Waves} in {Seconds}s");
    ObjectiveWaveActiveFormat = NSLOCTEXT("Objective", "WaveActive", "Wave {Wave} of {Waves}  |  Enemies: {Remaining}");
    ObjectiveShelterStatusFormat = NSLOCTEXT("Objective", "ShelterStatus", "Shelter {Health}%  |  Built {Built} / {Stages}");
    SpawnScatterRadius = 300.0f;
    MinSpawnDistanceFromPlayer = 3000.0f;
    Shelter = nullptr;
    CurrentWaveIndex = -1;
    WaveSpawnsRemaining = 0;
    bWaveActive = false;
    bWavesFinished = false;
    NextAreaAlertFormat = NSLOCTEXT("Objective", "NextAreaAlert", "Objective complete! The way to {Mission} is open");
    ObjectiveNextAreaFormat = NSLOCTEXT("Objective", "NextArea", "Head to the next area: {Mission}");
    ObjectiveExitFormat = NSLOCTEXT("Objective", "Exit", "Reach the exit");
    ObjectiveHazardsFormat = NSLOCTEXT("Objective", "Hazards", "Fires out: {Cleared} / {Hazards}");
    ObjectiveHazardsAndRescueFormat = NSLOCTEXT("Objective", "HazardsAndRescue", "{Hazards}\n{Rescue}");
    HazardReachExtent = FVector(250.0f, 250.0f, 300.0f);
    DispatcherTitleFormat = NSLOCTEXT("Dispatcher", "Title", "Raven Watch Dispatch: {Disaster}");
    bPauseForDispatcher = true;
    DispatcherOnceKey = NAME_None;
    DispatcherZOrder = 50;
    bRepeatBriefingInChain = false;
    bShowExitWaypoint = true;
    bReachedExit = false;
    ObjectiveEscortFormat = NSLOCTEXT("Objective", "Escort", "Survivors escorted: {Saved} / {Total}");
    bSpawnWavesBehindPlayer = false;
    EscortSurvivorClass = nullptr;
    EscortSurvivorCount = 5;
    EscortSpawnRadius = 400.0f;
    ObjectiveHoldoutFormat = NSLOCTEXT("Objective", "Holdout", "Hold out: {Time}");
    HoldoutSeconds = 120.0f;
    bHoldoutDone = false;
    bChainPending = false;
    bShowNextAreaWaypoint = false;
    bAwaitingNextArea = false;
    CurrentArea = 0;
}

void ARavenGameMode::BeginPlay()
{
    Super::BeginPlay();

    LivingTargets = 0;
    TotalSurvivors = 0;
    SurvivorsSaved = 0;
    SurvivorsLost = 0;
    TotalHazards = 0;
    HazardsCleared = 0;
    bObjectiveWon = false;
    bPlayerLost = false;
    bTrackingObjective = false;
    bMissionStarted = false;
    bChainPending = false;
    bShowNextAreaWaypoint = false;
    bAwaitingNextArea = false;
    CurrentArea = 0;
    bReachedExit = false;
    ExitZones.Reset();

    UWorld* World = GetWorld();
    if (World == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: World was null."));
        return;
    }

    if (LevelMusic)
    {
        LevelMusicComponent = UGameplayStatics::SpawnSound2D(this, LevelMusic);
    }

    // Dying while a generated level loads opens the lose screen
    BindPlayerDeath();

    // A generated level starts the mission itself once its chunks and navmesh are ready
    if (TActorIterator<AProcLevelGenerator>(World))
    {
        UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Waiting for the level generator."));
        return;
    }

    StartMission();
}

void ARavenGameMode::StartMission()
{
    if (bMissionStarted)
    {
        return;
    }
    bMissionStarted = true;

    // The player died while the level was loading. The lose screen is already up.
    if (bPlayerLost)
    {
        UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Player already lost. Mission not started."));
        return;
    }

    UWorld* World = GetWorld();
    if (World == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: World was null. Mission not started."));
        return;
    }

    for (TActorIterator<ABaseEnemy> It(World); It; ++It)
    {
        ABaseEnemy* Enemy = *It;
        if (Enemy && !Enemy->IsDead())
        {
            RegisterTarget(Enemy);
        }
    }

    for (TActorIterator<ABaseSpawner> It(World); It; ++It)
    {
        RegisterTarget(*It);
    }

    for (TActorIterator<ASurvivor> It(World); It; ++It)
    {
        RegisterSurvivor(*It);
    }

    for (TActorIterator<AExitZone> It(World); It; ++It)
    {
        RegisterExitZone(*It);
    }

    for (TActorIterator<AHazardZone> It(World); It; ++It)
    {
        RegisterHazard(*It);
    }

    // Already bound in BeginPlay. Again here in case the player spawned late. It never binds twice.
    BindPlayerDeath();

    SetUpChain();
    BeginObjective();
}

void ARavenGameMode::BeginObjective()
{
    if (EndRule == EMissionEndRule::EscortSurvivors)
    {
        SpawnEscortSurvivors();
    }

    bTrackingObjective = LivingTargets > 0;
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Living targets at start: %d. Survivors at start: %d."), LivingTargets, TotalSurvivors);

    const bool bNeedsSurvivors = EndRule == EMissionEndRule::RescueSurvivors || EndRule == EMissionEndRule::RescueAndClear || EndRule == EMissionEndRule::EscortSurvivors;
    if (bNeedsSurvivors && TotalSurvivors == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: End rule needs survivors but none are in the level. The level cannot be won."));
    }

    if (MinSurvivorsSaved > TotalSurvivors && TotalSurvivors > 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: MinSurvivorsSaved (%d) is more than the survivors in the level (%d). Using %d."), MinSurvivorsSaved, TotalSurvivors, TotalSurvivors);
        MinSurvivorsSaved = TotalSurvivors;
    }

    if ((EndRule == EMissionEndRule::ReachExit || EndRule == EMissionEndRule::EscortSurvivors) && ExitZones.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: End rule is %s but no exit zone is in the level. Add one with a spawn rule. The level cannot be won."), *UEnum::GetDisplayValueAsText(EndRule).ToString());
    }

    if (EndRule == EMissionEndRule::ClearHazards && TotalHazards == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: End rule is Clear Hazards but no hazards are in the level. Add them with a spawn rule or guard set. The level cannot be won."));
    }

    if (EndRule == EMissionEndRule::DefendShelter)
    {
        StartDefend();
    }

    if (EndRule == EMissionEndRule::Survive)
    {
        StartHoldout();
    }

    BroadcastObjective();
    ShowDispatcher();
}

void ARavenGameMode::SetUpChain()
{
    bChainPending = false;

    if (Generator == nullptr)
    {
        TActorIterator<AProcLevelGenerator> It(GetWorld());
        Generator = It ? *It : nullptr;
    }

    // Nothing follows the last area
    const int32 NextArea = CurrentArea + 1;
    if (Generator == nullptr || NextArea >= Generator->GetAreaCount())
    {
        return;
    }

    NextMission = Generator->GetAreaMission(NextArea);
    ChainGate = Generator->GetGateInto(NextArea);
    if (NextMission == nullptr || ChainGate == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Area %d was built without a mission or a gate. It stays closed."), NextArea + 1);
        return;
    }

    NextRules = NextMission->GameMode.LoadSynchronous();
    if (NextRules == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: %s has no Game Mode. Area %d keeps the current rules."), *NextMission->GetName(), NextArea + 1);
        NextRules = GetClass();
    }

    const UMissionDefinition* Mission = Generator->GetAreaMission(CurrentArea);
    bShowNextAreaWaypoint = Mission != nullptr && Mission->bShowNextMissionWaypoint;
    ChainGate->OnPlayerEnteredArea.AddDynamic(this, &ARavenGameMode::HandleEnteredNextArea);
    bChainPending = true;

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Chained to %s (%s). Area %d opens when this mission is won."),
        *NextMission->GetName(), *UEnum::GetDisplayValueAsText(NextRules->GetDefaultObject<ARavenGameMode>()->EndRule).ToString(), NextArea + 1);
}

bool ARavenGameMode::HandOffToNextMission()
{
    if (!bChainPending)
    {
        return false;
    }
    bChainPending = false;
    bAwaitingNextArea = true;

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Mission %d complete (%s). Gate open, waiting for the player in area %d."),
        CurrentArea + 1, *UEnum::GetDisplayValueAsText(EndRule).ToString(), CurrentArea + 2);

    if (ChainGate)
    {
        ChainGate->Open();
    }

    FFormatNamedArguments Args;
    Args.Add(TEXT("Mission"), NextMission->DisplayName);
    OnMissionAlert.Broadcast(FText::Format(NextAreaAlertFormat, Args));
    BroadcastObjective();
    return true;
}

void ARavenGameMode::HandleEnteredNextArea()
{
    if (!bAwaitingNextArea || bPlayerLost)
    {
        return;
    }
    bAwaitingNextArea = false;
    ++CurrentArea;

    // Spawners left in earlier areas stop, so they can't feed enemies into this mission
    for (TActorIterator<ABaseSpawner> It(GetWorld()); It; ++It)
    {
        if (!IsInCurrentArea(*It))
        {
            It->StopSpawning();
        }
    }

    // The next mission plays by its own game mode's rules
    if (NextRules)
    {
        CopyRulesFrom(NextRules->GetDefaultObject<ARavenGameMode>());
    }

    // Counts start fresh. The last mission's leftovers are no longer tracked.
    if (Shelter)
    {
        Shelter->OnShelterDestroyed.RemoveDynamic(this, &ARavenGameMode::HandleShelterDestroyed);
        Shelter = nullptr;
    }
    CountedTargets.Reset();
    CountedSurvivors.Reset();
    CountedHazards.Reset();
    LivingTargets = 0;
    TotalSurvivors = 0;
    SurvivorsSaved = 0;
    SurvivorsLost = 0;
    TotalHazards = 0;
    HazardsCleared = 0;
    bTrackingObjective = false;
    for (const TWeakObjectPtr<AExitZone>& Zone : ExitZones)
    {
        if (Zone.IsValid())
        {
            Zone->OnPlayerReached.RemoveDynamic(this, &ARavenGameMode::HandleExitReached);
        }
    }
    ExitZones.Reset();
    bReachedExit = false;
    bHoldoutDone = false;
    GetWorldTimerManager().ClearTimer(HoldoutTimerHandle);
    GetWorldTimerManager().ClearTimer(HoldoutTickHandle);
    StopWaves();
    CurrentWaveIndex = -1;
    bWavesFinished = false;

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Mission %d started: %s (%s)."),
        CurrentArea + 1, *NextMission->GetName(), *UEnum::GetDisplayValueAsText(EndRule).ToString());

    // This area's actors appear now, and the mission counts exactly those
    const TArray<AActor*> Placed = Generator ? Generator->SpawnArea(CurrentArea) : TArray<AActor*>();
    for (AActor* Actor : Placed)
    {
        if (ASurvivor* Survivor = Cast<ASurvivor>(Actor))
        {
            RegisterSurvivor(Survivor);
        }
        else if (Cast<ABaseEnemy>(Actor) || Cast<ABaseSpawner>(Actor))
        {
            RegisterTarget(Actor);
        }
        else if (AExitZone* Zone = Cast<AExitZone>(Actor))
        {
            RegisterExitZone(Zone);
        }
        else if (AHazardZone* Hazard = Cast<AHazardZone>(Actor))
        {
            RegisterHazard(Hazard);
        }
    }

    // Gets the area after this one ready, if the chain goes on
    SetUpChain();
    BeginObjective();
}

void ARavenGameMode::CopyRulesFrom(const ARavenGameMode* Rules)
{
    if (Rules == nullptr)
    {
        return;
    }

    EndRule = Rules->EndRule;
    MinSurvivorsSaved = Rules->MinSurvivorsSaved;
    bEnemiesHuntSurvivors = Rules->bEnemiesHuntSurvivors;
    bShowExitWaypoint = Rules->bShowExitWaypoint;
    HoldoutSeconds = Rules->HoldoutSeconds;
    bAmbushSurvivors = Rules->bAmbushSurvivors;
    AmbushEnemyClass = Rules->AmbushEnemyClass;
    AmbushChance = Rules->AmbushChance;
    AmbushCountMin = Rules->AmbushCountMin;
    AmbushCountMax = Rules->AmbushCountMax;
    AmbushDelay = Rules->AmbushDelay;
    AmbushSpawnDistance = Rules->AmbushSpawnDistance;
    DefendWaves = Rules->DefendWaves;
    EnemySpawnTag = Rules->EnemySpawnTag;
    SpawnScatterRadius = Rules->SpawnScatterRadius;
    MinSpawnDistanceFromPlayer = Rules->MinSpawnDistanceFromPlayer;
    bSpawnWavesBehindPlayer = Rules->bSpawnWavesBehindPlayer;
    EscortSurvivorClass = Rules->EscortSurvivorClass;
    EscortSurvivorCount = Rules->EscortSurvivorCount;
    EscortSpawnRadius = Rules->EscortSpawnRadius;
    ObjectiveHazardsFormat = Rules->ObjectiveHazardsFormat;
    ObjectiveHazardsAndRescueFormat = Rules->ObjectiveHazardsAndRescueFormat;
    HazardReachExtent = Rules->HazardReachExtent;
    DispatcherClass = Rules->DispatcherClass;
    DispatcherTitleFormat = Rules->DispatcherTitleFormat;
    DispatcherOrdersFormat = Rules->DispatcherOrdersFormat;
    bPauseForDispatcher = Rules->bPauseForDispatcher;
    bRepeatBriefingInChain = Rules->bRepeatBriefingInChain;
    DispatcherOnceKey = Rules->DispatcherOnceKey;
    DispatcherZOrder = Rules->DispatcherZOrder;
}

bool ARavenGameMode::IsInCurrentArea(const AActor* Actor) const
{
    if (Actor == nullptr)
    {
        return false;
    }
    if (Generator == nullptr || Generator->GetAreaCount() < 2)
    {
        return true;
    }
    return Generator->GetAreaAt(Actor->GetActorLocation()) == CurrentArea;
}

bool ARavenGameMode::GetWaypoint(FVector& OutLocation) const
{
    if (bAwaitingNextArea)
    {
        if (!bShowNextAreaWaypoint || Generator == nullptr)
        {
            return false;
        }
        OutLocation = Generator->GetAreaStartLocation(CurrentArea + 1);
        return true;
    }

    if (!bShowExitWaypoint || !bMissionStarted || bObjectiveWon || bPlayerLost)
    {
        return false;
    }
    const bool bLeadingSurvivors = EndRule == EMissionEndRule::EscortSurvivors && IsAnyoneFollowing();
    if (EndRule != EMissionEndRule::ReachExit && !bLeadingSurvivors)
    {
        return false;
    }

    // The nearest exit zone to the player
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (Player == nullptr)
    {
        return false;
    }

    float BestDistSq = TNumericLimits<float>::Max();
    bool bFound = false;
    for (const TWeakObjectPtr<AExitZone>& Zone : ExitZones)
    {
        if (!Zone.IsValid())
        {
            continue;
        }
        const float DistSq = FVector::DistSquared(Zone->GetActorLocation(), Player->GetActorLocation());
        if (DistSq < BestDistSq)
        {
            BestDistSq = DistSq;
            OutLocation = Zone->GetActorLocation();
            bFound = true;
        }
    }
    return bFound;
}

void ARavenGameMode::RegisterExitZone(AExitZone* Zone)
{
    if (Zone == nullptr || ExitZones.Contains(Zone))
    {
        return;
    }

    ExitZones.Add(Zone);
    Zone->OnPlayerReached.AddUniqueDynamic(this, &ARavenGameMode::HandleExitReached);
}

void ARavenGameMode::HandleExitReached(AExitZone* Zone)
{
    if (EndRule != EMissionEndRule::ReachExit || bReachedExit || bAwaitingNextArea || !ExitZones.Contains(Zone))
    {
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Player reached exit zone %s."), *Zone->GetName());
    bReachedExit = true;
    CheckObjective();
}

void ARavenGameMode::SetLevelMusicPaused(bool bPaused)
{
    if (LevelMusicComponent)
    {
        LevelMusicComponent->SetPaused(bPaused);
    }
}

void ARavenGameMode::RegisterTarget(AActor* Target)
{
    if (Target == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: RegisterTarget called with a null actor."));
        return;
    }

    if (CountedTargets.Contains(Target))
    {
        return;
    }

    UHealthComponent* Health = Target->FindComponentByClass<UHealthComponent>();
    if (Health == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: %s has no health component."), *Target->GetName());
        return;
    }

    CountedTargets.Add(Target);
    LivingTargets++;
    Health->OnDeath.AddDynamic(this, &ARavenGameMode::RemoveTarget);

    // Enemies that arrive later, like ambushes, still have to die for "Clear" rules
    bTrackingObjective = true;

    BroadcastObjective();

}

void ARavenGameMode::TargetDestroyed(AActor* Target)
{
    if (Target != nullptr)
    {
        CountedTargets.Remove(Target);
    }

    RecountTargets();
}

void ARavenGameMode::RemoveTarget(float Ratio)
{
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Target down. Health ratio %f."), Ratio);
    RecountTargets();
}

void ARavenGameMode::RecountTargets()
{
    int32 StillAlive = 0;

    for (const TWeakObjectPtr<AActor>& Entry : CountedTargets)
    {
        AActor* Target = Entry.Get();
        if (Target == nullptr)
        {
            continue;
        }

        if (const ABaseEnemy* Enemy = Cast<ABaseEnemy>(Target))
        {
            if (Enemy->IsDead())
            {
                continue;
            }
        }

        const UHealthComponent* Health = Target->FindComponentByClass<UHealthComponent>();
        if (Health == nullptr || Health->GetHealthRatio() <= 0.0f)
        {
            continue;
        }

        StillAlive++;
    }

    LivingTargets = StillAlive;
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Living targets %d."), LivingTargets);

    CheckObjective();
}
void ARavenGameMode::RegisterSurvivor(ASurvivor* Survivor)
{
    if (Survivor == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: RegisterSurvivor called with a null survivor."));
        return;
    }

    if (CountedSurvivors.Contains(Survivor))
    {
        return;
    }

    CountedSurvivors.Add(Survivor);
    TotalSurvivors++;
    Survivor->OnSurvivorFinished.AddDynamic(this, &ARavenGameMode::HandleSurvivorFinished);
    Survivor->OnSurvivorFreed.AddDynamic(this, &ARavenGameMode::HandleSurvivorFreed);

    if (bEnemiesHuntSurvivors)
    {
        Survivor->SetHuntedByEnemies(true);
    }
    Survivor->SetFollowsPlayer(EndRule == EMissionEndRule::EscortSurvivors);
}

void ARavenGameMode::SpawnEscortSurvivors()
{
    UWorld* World = GetWorld();
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    if (EscortSurvivorCount <= 0 || World == nullptr || Player == nullptr)
    {
        return;
    }
    if (EscortSurvivorClass == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Escort Survivor Class is empty. Set it on the game mode Blueprint."));
        return;
    }

    // Lift by the capsule so they stand on the floor
    float HalfHeight = 0.0f;
    if (const ACharacter* Defaults = EscortSurvivorClass->GetDefaultObject<ACharacter>())
    {
        HalfHeight = Defaults->GetCapsuleComponent() ? Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.0f;
    }

    UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

    int32 Spawned = 0;
    for (int32 i = 0; i < EscortSurvivorCount; ++i)
    {
        // A random reachable point near the player, or a ring around them without a NavMesh
        const float Angle = 2.0f * PI * i / EscortSurvivorCount;
        FVector Location = Player->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * EscortSpawnRadius;
        FNavLocation Point;
        if (NavSys && NavSys->GetRandomReachablePointInRadius(Player->GetActorLocation(), EscortSpawnRadius, Point))
        {
            Location = Point.Location + FVector(0.0f, 0.0f, HalfHeight);
        }

        const FRotator Facing(0.0f, Player->GetActorRotation().Yaw, 0.0f);
        ASurvivor* Survivor = World->SpawnActor<ASurvivor>(EscortSurvivorClass, Location, Facing, Params);
        if (Survivor == nullptr)
        {
            continue;
        }

        RegisterSurvivor(Survivor);
        Survivor->JoinPlayer();
        Spawned++;
    }

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Escort of %d survivors. %d must reach an exit."), Spawned, MinSurvivorsSaved);
}

bool ARavenGameMode::IsAnyoneFollowing() const
{
    for (const TWeakObjectPtr<AActor>& Ptr : CountedSurvivors)
    {
        const ASurvivor* Survivor = Cast<ASurvivor>(Ptr.Get());
        if (Survivor && Survivor->GetSurvivorState() == ESurvivorState::Following)
        {
            return true;
        }
    }
    return false;
}

void ARavenGameMode::GetLivingSurvivors(TArray<ASurvivor*>& OutSurvivors) const
{
    OutSurvivors.Reset();
    for (const TWeakObjectPtr<AActor>& Ptr : CountedSurvivors)
    {
        ASurvivor* Survivor = Cast<ASurvivor>(Ptr.Get());
        if (Survivor && Survivor->IsAlive())
        {
            OutSurvivors.Add(Survivor);
        }
    }
}

void ARavenGameMode::HandleSurvivorFinished(ASurvivor* Survivor, bool bEscaped)
{
    // A survivor from an earlier mission finishing after the next one started doesn't count
    if (Survivor == nullptr || !CountedSurvivors.Contains(Survivor))
    {
        return;
    }

    if (bEscaped)
    {
        SurvivorsSaved++;
    }
    else
    {
        SurvivorsLost++;

        FFormatNamedArguments Args;
        Args.Add(TEXT("Lost"), SurvivorsLost);
        Args.Add(TEXT("Left"), FMath::Max(TotalSurvivors - SurvivorsSaved - SurvivorsLost, 0));
        OnMissionAlert.Broadcast(FText::Format(SurvivorLostAlertFormat, Args));
    }

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Survivors saved %d, lost %d, of %d."), SurvivorsSaved, SurvivorsLost, TotalSurvivors);

    CheckObjective();
}

void ARavenGameMode::RegisterHazard(AHazardZone* Hazard)
{
    if (Hazard == nullptr || !Hazard->CountsForObjective() || CountedHazards.Contains(Hazard))
    {
        return;
    }

    // A fire inside a wreck the player can't get into still burns, but the mission doesn't ask for it
    if (EndRule == EMissionEndRule::ClearHazards && !CanReachHazard(*Hazard))
    {
        return;
    }

    CountedHazards.Add(Hazard);
    TotalHazards++;

    // One already out still counts, as cleared
    if (!Hazard->IsActive())
    {
        HazardsCleared++;
        return;
    }
    Hazard->OnHazardCleared.AddDynamic(this, &ARavenGameMode::HandleHazardCleared);
}

void ARavenGameMode::GetActiveHazards(TArray<AHazardZone*>& OutHazards) const
{
    OutHazards.Reset();
    // Only a mission about putting fires out marks them
    if (EndRule != EMissionEndRule::ClearHazards)
    {
        return;
    }
    for (const TWeakObjectPtr<AActor>& Counted : CountedHazards)
    {
        AHazardZone* Hazard = Cast<AHazardZone>(Counted.Get());
        if (Hazard && Hazard->IsActive())
        {
            OutHazards.Add(Hazard);
        }
    }
}

bool ARavenGameMode::CanReachHazard(const AHazardZone& Hazard) const
{
    UWorld* World = GetWorld();
    UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
    const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);

    // With no navmesh or player to test from, it counts as before
    if (Nav == nullptr || Player == nullptr)
    {
        return true;
    }

    FNavLocation Goal;
    if (!Nav->ProjectPointToNavigation(Hazard.GetActorLocation(), Goal, HazardReachExtent))
    {
        return false;
    }
    const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, Player->GetActorLocation(), Goal.Location);
    return Path && Path->IsValid() && !Path->IsPartial();
}

void ARavenGameMode::HandleHazardCleared(AHazardZone* Hazard)
{
    // A hazard from an earlier mission cleared after the next one started doesn't count
    if (Hazard == nullptr || !CountedHazards.Contains(Hazard))
    {
        return;
    }

    HazardsCleared++;
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Hazards cleared %d of %d."), HazardsCleared, TotalHazards);

    CheckObjective();
}

void ARavenGameMode::HandleSurvivorFreed(ASurvivor* Survivor)
{
    // Escort waves start with the first survivor freed. The waypoint to the exit shows from now on.
    if (EndRule == EMissionEndRule::EscortSurvivors && Survivor && !bObjectiveWon && !bPlayerLost)
    {
        if (CurrentWaveIndex < 0)
        {
            StartWaves();
        }
        BroadcastObjective();
    }

    if (!bAmbushSurvivors || Survivor == nullptr)
    {
        return;
    }

    // Ambush missions let survivors be hurt once they start running
    Survivor->SetCanBeDamaged(true);

    if (FMath::FRand() >= AmbushChance)
    {
        UE_LOG(LogTemp, Log, TEXT("RavenGameMode: %s was not ambushed."), *Survivor->GetName());
        return;
    }

    if (AmbushDelay <= 0.0f)
    {
        SpawnAmbush(Survivor);
        return;
    }

    FTimerHandle AmbushTimer;
    GetWorldTimerManager().SetTimer(AmbushTimer,
        FTimerDelegate::CreateUObject(this, &ARavenGameMode::SpawnAmbush, TWeakObjectPtr<ASurvivor>(Survivor)),
        AmbushDelay, false);
}

void ARavenGameMode::SpawnAmbush(TWeakObjectPtr<ASurvivor> SurvivorPtr)
{
    ASurvivor* Survivor = SurvivorPtr.Get();

    // Already escaped, already dead, or the level is over
    const bool bRunning = Survivor && (Survivor->GetSurvivorState() == ESurvivorState::Fleeing || Survivor->GetSurvivorState() == ESurvivorState::Following);
    if (!bRunning || bObjectiveWon || bPlayerLost)
    {
        return;
    }

    if (AmbushEnemyClass == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: AmbushEnemyClass is none. Set it on the game mode Blueprint."));
        return;
    }

    UWorld* World = GetWorld();
    UNavigationSystemV1* NavSys = World ? UNavigationSystemV1::GetCurrent(World) : nullptr;
    if (NavSys == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: No navigation system. Ambush skipped."));
        return;
    }

    // Lift spawns by the enemy's capsule so they stand on the floor
    const ACharacter* EnemyDefaults = AmbushEnemyClass->GetDefaultObject<ACharacter>();
    const float HalfHeight = (EnemyDefaults && EnemyDefaults->GetCapsuleComponent())
        ? EnemyDefaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
        : 0.0f;

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;

    const FVector SurvivorLocation = Survivor->GetActorLocation();
    const int32 Count = FMath::RandRange(AmbushCountMin, FMath::Max(AmbushCountMin, AmbushCountMax));
    int32 Spawned = 0;

    for (int32 Index = 0; Index < Count; ++Index)
    {
        // Prefer a point at least half the distance away so they do not pop in on top of the survivor
        FNavLocation Point;
        bool bFound = false;
        for (int32 Try = 0; Try < 5; ++Try)
        {
            if (NavSys->GetRandomReachablePointInRadius(SurvivorLocation, AmbushSpawnDistance, Point))
            {
                bFound = true;
                if (FVector::Dist(Point.Location, SurvivorLocation) >= AmbushSpawnDistance * 0.5f)
                {
                    break;
                }
            }
        }

        if (!bFound)
        {
            continue;
        }

        const FVector Location = Point.Location + FVector(0.0f, 0.0f, HalfHeight);
        const FRotator Facing(0.0f, (SurvivorLocation - Location).Rotation().Yaw, 0.0f);

        ABaseEnemy* Enemy = World->SpawnActor<ABaseEnemy>(AmbushEnemyClass, Location, Facing, Params);
        if (Enemy == nullptr)
        {
            continue;
        }

        if (Enemy->GetController() == nullptr)
        {
            Enemy->SpawnDefaultController();
        }

        ABaseEnemyController* EnemyAI = Cast<ABaseEnemyController>(Enemy->GetController());
        if (EnemyAI == nullptr)
        {
            UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Ambush enemy has no BaseEnemyController. Removed."));
            Enemy->Destroy();
            continue;
        }

        EnemyAI->SetForcedTarget(Survivor);
        RegisterTarget(Enemy);
        Spawned++;
    }

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Ambush of %d on %s."), Spawned, *Survivor->GetName());
}

FText ARavenGameMode::GetObjectiveText() const
{
    if (bAwaitingNextArea && NextMission)
    {
        FFormatNamedArguments NextArgs;
        NextArgs.Add(TEXT("Mission"), NextMission->DisplayName);
        return FText::Format(ObjectiveNextAreaFormat, NextArgs);
    }

    const FFormatNamedArguments Args = GetObjectiveArgs();

    const FText Enemies = FText::Format(ObjectiveEnemiesFormat, Args);

    FText Rescue = FText::Format(ObjectiveRescueFormat, Args);
    if (SurvivorsLost > 0)
    {
        Rescue = FText::Format(NSLOCTEXT("Objective", "RescueWithLost", "{0}   {1}"),
            Rescue, FText::Format(ObjectiveLostFormat, Args));
    }

    switch (EndRule)
    {
    case EMissionEndRule::RescueSurvivors:
        return Rescue;

    case EMissionEndRule::RescueAndClear:
        return FText::Format(NSLOCTEXT("Objective", "Both", "{0}\n{1}"), Rescue, Enemies);

    case EMissionEndRule::DefendShelter:
        return GetDefendObjectiveText();

    case EMissionEndRule::ReachExit:
        return ObjectiveExitFormat;

    case EMissionEndRule::EscortSurvivors:
    {
        FText Escort = FText::Format(ObjectiveEscortFormat, Args);
        if (SurvivorsLost > 0)
        {
            Escort = FText::Format(NSLOCTEXT("Objective", "EscortWithLost", "{0}   {1}"),
                Escort, FText::Format(ObjectiveLostFormat, Args));
        }
        return Escort;
    }

    case EMissionEndRule::Survive:
    {
        const int32 Seconds = GetHoldoutSecondsLeft();
        FFormatNamedArguments TimeArgs;
        TimeArgs.Add(TEXT("Time"), FText::FromString(FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60)));
        return FText::Format(ObjectiveHoldoutFormat, TimeArgs);
    }

    case EMissionEndRule::ClearHazards:
    {
        // The rescue line shows under it only when there are survivors to save
        const FText Hazards = FText::Format(ObjectiveHazardsFormat, Args);
        if (TotalSurvivors == 0)
        {
            return Hazards;
        }
        FFormatNamedArguments Lines;
        Lines.Add(TEXT("Hazards"), Hazards);
        Lines.Add(TEXT("Rescue"), Rescue);
        return FText::Format(ObjectiveHazardsAndRescueFormat, Lines);
    }

    case EMissionEndRule::ClearEnemies:
    default:
        return Enemies;
    }
}

FFormatNamedArguments ARavenGameMode::GetObjectiveArgs() const
{
    FFormatNamedArguments Args;
    Args.Add(TEXT("Remaining"), FMath::Max(LivingTargets, 0));
    Args.Add(TEXT("Saved"), SurvivorsSaved);
    Args.Add(TEXT("Total"), TotalSurvivors);
    Args.Add(TEXT("Lost"), SurvivorsLost);
    Args.Add(TEXT("Needed"), MinSurvivorsSaved);
    Args.Add(TEXT("Cleared"), HazardsCleared);
    Args.Add(TEXT("Hazards"), TotalHazards);
    const int32 Seconds = GetHoldoutSecondsLeft();
    Args.Add(TEXT("Time"), FText::FromString(FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60)));
    return Args;
}

void ARavenGameMode::ShowDispatcher()
{
    UWorld* World = GetWorld();
    APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
    if (!DispatcherClass || DispatcherOrdersFormat.IsEmpty() || PlayerController == nullptr)
    {
        return;
    }

    // Players who turned the dispatcher off in the settings get no calls
    UCodeGameInstance* GameInstance = GetGameInstance<UCodeGameInstance>();
    if (GameInstance && !GameInstance->bDispatcherEnabled)
    {
        return;
    }

    // A one-time call stays quiet once this run has heard it
    if (!DispatcherOnceKey.IsNone() && GameInstance && !GameInstance->MarkCallSeen(DispatcherOnceKey))
    {
        return;
    }

    UWBP_Dispatcher* Call = CreateWidget<UWBP_Dispatcher>(PlayerController, DispatcherClass);
    if (Call == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: CreateWidget failed for DispatcherClass."));
        return;
    }

    // What hit the city comes from the disaster the generator picked, what to do from this mission's rules.
    // Later missions of a chain are on the same map, so they skip what hit the city unless told to repeat it.
    const UDisasterType* Disaster = Generator ? Generator->GetDisaster() : nullptr;
    const bool bShowBriefing = Disaster && (CurrentArea == 0 || bRepeatBriefingInChain);
    FFormatNamedArguments TitleArgs;
    TitleArgs.Add(TEXT("Disaster"), Disaster ? Disaster->DisplayName : FText::GetEmpty());
    Call->ShowCall(FText::Format(DispatcherTitleFormat, TitleArgs), bShowBriefing ? GetBriefingText(*Disaster) : FText::GetEmpty(), FText::Format(DispatcherOrdersFormat, GetObjectiveArgs()));
    Call->OnClosed.AddDynamic(this, &ARavenGameMode::HandleDispatcherClosed);
    Call->AddToViewport(DispatcherZOrder);

    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(Call->TakeWidget());
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PlayerController->SetInputMode(InputMode);
    PlayerController->bShowMouseCursor = true;
    if (bPauseForDispatcher)
    {
        UGameplayStatics::SetGamePaused(this, true);
    }
}

FText ARavenGameMode::GetBriefingText(const UDisasterType& Disaster) const
{
    // Seeded by the level, so a chain or a replay of the same map names the same people
    FRandomStream Stream(Generator ? Generator->GetUsedSeed() : 0);
    FFormatNamedArguments Args;
    for (const TPair<FString, TObjectPtr<UNameGenerator>>& Entry : Disaster.BriefingNames)
    {
        if (Entry.Value)
        {
            Args.Add(Entry.Key, FText::FromString(Entry.Value->MakeName(Stream)));
        }
    }
    return FText::Format(Disaster.Briefing, Args);
}

void ARavenGameMode::HandleDispatcherClosed()
{
    UGameplayStatics::SetGamePaused(this, false);
    if (APlayerController* PlayerController = GetWorld()->GetFirstPlayerController())
    {
        PlayerController->SetInputMode(FInputModeGameOnly());
        PlayerController->bShowMouseCursor = false;
        PlayerController->FlushPressedKeys();
    }
}

void ARavenGameMode::BroadcastObjective()
{
    OnObjectiveChanged.Broadcast(GetObjectiveText());
}

void ARavenGameMode::CheckObjective()
{

    BroadcastObjective();

    // Nothing to check while the player walks to the next area
    if (bObjectiveWon || bPlayerLost || bAwaitingNextArea)
    {
        return;
    }

    // Enemies count as cleared only if the level started with some
    const bool bEnemiesCleared = bTrackingObjective && LivingTargets <= 0;

    // Every survivor has escaped or died
    const bool bSurvivorsFinished = TotalSurvivors > 0 && (SurvivorsSaved + SurvivorsLost) >= TotalSurvivors;
    const bool bEnoughSaved = SurvivorsSaved >= MinSurvivorsSaved;

    bool bWin = false;
    bool bLose = false;

    switch (EndRule)
    {
    case EMissionEndRule::ClearEnemies:
        bWin = bEnemiesCleared;
        break;

    case EMissionEndRule::RescueSurvivors:
        bWin = bSurvivorsFinished && bEnoughSaved;
        bLose = bSurvivorsFinished && !bEnoughSaved;
        break;

    case EMissionEndRule::EscortSurvivors:

        // Won the moment enough are out. Lost once too few are left alive to make it.
        bWin = TotalSurvivors > 0 && bEnoughSaved;
        bLose = TotalSurvivors > 0 && TotalSurvivors - SurvivorsLost < MinSurvivorsSaved;
        break;

    case EMissionEndRule::RescueAndClear:

        // A level with no enemies only needs the rescue
        bWin = bSurvivorsFinished && bEnoughSaved && (bEnemiesCleared || !bTrackingObjective);
        bLose = bSurvivorsFinished && !bEnoughSaved;
        break;

    case EMissionEndRule::DefendShelter:

        // Losing is handled by HandleShelterDestroyed and player death
        bWin = bWavesFinished;
        break;

    case EMissionEndRule::ReachExit:

        // Losing is handled by player death
        bWin = bReachedExit;
        break;

    case EMissionEndRule::Survive:

        // Losing is handled by player death
        bWin = bHoldoutDone;
        break;

    case EMissionEndRule::ClearHazards:
    {
        // Every hazard out, and every survivor finished with enough saved. A level with no survivors only needs the hazards.
        const bool bHazardsCleared = TotalHazards > 0 && HazardsCleared >= TotalHazards;
        bWin = bHazardsCleared && (TotalSurvivors == 0 || (bSurvivorsFinished && bEnoughSaved));
        bLose = bSurvivorsFinished && !bEnoughSaved;
        break;
    }
    }

    if (bLose)
    {
        UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Too many survivors lost. Saved %d, needed %d."), SurvivorsSaved, MinSurvivorsSaved);

        // bPlayerLost also means the mission failed
        bPlayerLost = true;
        ShowLoseScreen();
        return;
    }

    if (bWin)
    {
        StopWaves();

        // Escort survivors still with the player are done once the mission is won, so they don't trail into the next area
        if (EndRule == EMissionEndRule::EscortSurvivors)
        {
            TArray<ASurvivor*> Leftover;
            GetLivingSurvivors(Leftover);
            for (ASurvivor* Survivor : Leftover)
            {
                Survivor->Destroy();
            }
        }

        // A mission with another chained after it opens the way to the next instead of ending the level
        if (HandOffToNextMission())
        {
            return;
        }

        bObjectiveWon = true;
        ShowWinScreen();
    }
}

void ARavenGameMode::ShowWinScreen()
{
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Mission won (%s)."), *UEnum::GetDisplayValueAsText(EndRule).ToString());

    UWorld* World = GetWorld();
    if (World == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: World was null. Win screen was not shown."));
        return;
    }

    APlayerController* PlayerController = World->GetFirstPlayerController();
    if (PlayerController == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Player controller was null. Win screen was not shown."));
        return;
    }

    if (ABasePlayer* Player = Cast<ABasePlayer>(PlayerController->GetPawn()))
    {
        Player->DisableInput(PlayerController);
    }

    PlayerController->bShowMouseCursor = true;

    if (EndResultsClass == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: EndResultsClass is none. Set it on BP_RavenGameMode."));
        return;
    }

    UWBP_EndResults* EndResults = CreateWidget<UWBP_EndResults>(PlayerController, EndResultsClass);
    if (EndResults == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: CreateWidget failed for EndResultsClass."));
        return;
    }

    EndResults->AddToViewport();
    EndResults->WinConditionMet();

    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(EndResults->TakeWidget());
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PlayerController->SetInputMode(InputMode);
    PlayerController->FlushPressedKeys();
}

void ARavenGameMode::BindPlayerDeath()
{
    for (TActorIterator<ABasePlayer> It(GetWorld()); It; ++It)
    {
        ABasePlayer* Player = *It;
        if (Player == nullptr)
        {
            continue;
        }

        if (UHealthComponent* Health = Player->FindComponentByClass<UHealthComponent>())
        {
            Health->OnDeath.AddUniqueDynamic(this, &ARavenGameMode::HandlePlayerDeath);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Player has no health component. Death will not open the lose menu."));
        }
        return;
    }

    UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: No player found to watch for death yet."));
}


void ARavenGameMode::HandlePlayerDeath(float Ratio)
{
    if (bPlayerLost || bObjectiveWon)
    {
        return;
    }

    bPlayerLost = true;
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Player died. Health ratio %f."), Ratio);

    // The holdout clock stops where the player fell
    GetWorldTimerManager().PauseTimer(HoldoutTimerHandle);
    GetWorldTimerManager().ClearTimer(HoldoutTickHandle);
    BroadcastObjective();

    ShowLoseScreen();
}

void ARavenGameMode::ShowLoseScreen()
{
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Mission lost (%s)."), *UEnum::GetDisplayValueAsText(EndRule).ToString());

    UWorld* World = GetWorld();
    if (World == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: World was null. Lose screen was not shown."));
        return;
    }

    APlayerController* PlayerController = World->GetFirstPlayerController();
    if (PlayerController == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Player controller was null. Lose screen was not shown."));
        return;
    }

    if (ABasePlayer* Player = Cast<ABasePlayer>(PlayerController->GetPawn()))
    {
        Player->DisableInput(PlayerController);
    }

    PlayerController->bShowMouseCursor = true;

    if (EndResultsClass == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: EndResultsClass is none. Set it on BP_RavenGameMode."));
        return;
    }

    UWBP_EndResults* EndResults = CreateWidget<UWBP_EndResults>(PlayerController, EndResultsClass);
    if (EndResults == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: CreateWidget failed for EndResultsClass."));
        return;
    }

    // Leave the switcher on the lose page. WinConditionMet() is the win page.
    EndResults->AddToViewport();

    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(EndResults->TakeWidget());
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PlayerController->SetInputMode(InputMode);
    PlayerController->FlushPressedKeys();
}

void ARavenGameMode::StartDefend()
{
    UWorld* World = GetWorld();
    CurrentWaveIndex = -1;
    WaveSpawnsRemaining = 0;
    bWaveActive = false;
    bWavesFinished = false;
    WaveEnemies.Reset();

    // In a chain, the shelter in this mission's area
    for (TActorIterator<AShelter> It(World); It; ++It)
    {
        if (IsInCurrentArea(*It))
        {
            Shelter = *It;
            break;
        }
    }
    if (Shelter == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: End rule is Establish Shelter but no shelter is in the level."));
        return;
    }
    Shelter->OnShelterDestroyed.AddDynamic(this, &ARavenGameMode::HandleShelterDestroyed);

    // Keep the shelter % on the HUD current
    if (UHealthComponent* ShelterHealth = Shelter->FindComponentByClass<UHealthComponent>())
    {
        ShelterHealth->OnHurt.AddDynamic(this, &ARavenGameMode::HandleShelterHealthChanged);
        ShelterHealth->OnHeal.AddDynamic(this, &ARavenGameMode::HandleShelterHealthChanged);
    }

    if (!FindWaveSpawnPoints())
    {
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Establish Shelter with %d waves and %d spawn points."), DefendWaves.Num(), SpawnPoints.Num());

    if (Shelter->GetBuiltStages() > 0)
    {
        QueueWave(0);
    }
    else
    {
        // Waves start when the player starts building
        Shelter->OnStageBuilt.AddDynamic(this, &ARavenGameMode::HandleShelterStageBuilt);
        UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Waiting for the player to start the shelter."));
    }
}

bool ARavenGameMode::FindWaveSpawnPoints()
{
    AMissionMarker::FindMarkers(this, EnemySpawnTag, SpawnPoints);

    // In a chain, waves only come from this mission's area
    SpawnPoints.RemoveAll([this](const AMissionMarker* Marker) { return !IsInCurrentArea(Marker); });
    if (SpawnPoints.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: No markers with %s. Set Enemy Spawn Tag on the game mode and place markers. No waves will spawn."), *EnemySpawnTag.ToString());
        return false;
    }

    if (DefendWaves.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: DefendWaves is empty. Add waves on the game mode Blueprint."));
        return false;
    }
    return true;
}

void ARavenGameMode::StopWaves()
{
    GetWorldTimerManager().ClearTimer(WaveTimerHandle);
    GetWorldTimerManager().ClearTimer(SpawnTimerHandle);
    GetWorldTimerManager().ClearTimer(CountdownTimerHandle);
    WaveSpawnsRemaining = 0;
    bWaveActive = false;
}

void ARavenGameMode::StartHoldout()
{
    bHoldoutDone = false;
    GetWorldTimerManager().SetTimer(HoldoutTimerHandle, this, &ARavenGameMode::HandleHoldoutFinished, HoldoutSeconds, false);
    GetWorldTimerManager().SetTimer(HoldoutTickHandle, this, &ARavenGameMode::BroadcastObjective, 1.0f, true);
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Timed Holdout for %.0f seconds."), HoldoutSeconds);

    StartWaves();
}

void ARavenGameMode::StartWaves()
{
    CurrentWaveIndex = -1;
    WaveSpawnsRemaining = 0;
    bWaveActive = false;
    bWavesFinished = false;
    WaveEnemies.Reset();

    // Waves are optional here. Without them the level's own spawners keep the pressure on.
    if (DefendWaves.Num() > 0 && FindWaveSpawnPoints())
    {
        UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Waves: %d, spawn points: %d."), DefendWaves.Num(), SpawnPoints.Num());
        QueueWave(0);
    }
}

void ARavenGameMode::HandleHoldoutFinished()
{
    GetWorldTimerManager().ClearTimer(HoldoutTickHandle);
    if (bObjectiveWon || bPlayerLost || bAwaitingNextArea || EndRule != EMissionEndRule::Survive)
    {
        return;
    }

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Held out for %.0f seconds."), HoldoutSeconds);
    bHoldoutDone = true;
    StopWaves();
    CheckObjective();
}

int32 ARavenGameMode::GetHoldoutSecondsLeft() const
{
    if (EndRule != EMissionEndRule::Survive)
    {
        return 0;
    }
    // Paused when the player died, gone once it ran out
    if (!GetWorldTimerManager().TimerExists(HoldoutTimerHandle))
    {
        return bHoldoutDone ? 0 : FMath::CeilToInt(HoldoutSeconds);
    }
    return FMath::Max(FMath::CeilToInt(GetWorldTimerManager().GetTimerRemaining(HoldoutTimerHandle)), 0);
}

void ARavenGameMode::QueueWave(int32 WaveIndex)
{
    if (!DefendWaves.IsValidIndex(WaveIndex))
    {
        return;
    }

    CurrentWaveIndex = WaveIndex;
    const float Delay = DefendWaves[WaveIndex].Delay;
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Wave %d of %d in %.0f seconds."), WaveIndex + 1, DefendWaves.Num(), Delay);

    if (Delay <= 0.0f)
    {
        BeginWave();
    }
    else
    {
        GetWorldTimerManager().SetTimer(WaveTimerHandle, this, &ARavenGameMode::BeginWave, Delay, false);
        GetWorldTimerManager().SetTimer(CountdownTimerHandle, this, &ARavenGameMode::BroadcastObjective, 1.0f, true);
    }

    BroadcastObjective();
}

void ARavenGameMode::BeginWave()
{
    if (bObjectiveWon || bPlayerLost || !DefendWaves.IsValidIndex(CurrentWaveIndex))
    {
        return;
    }
    GetWorldTimerManager().ClearTimer(CountdownTimerHandle);

    const FDefendWave& Wave = DefendWaves[CurrentWaveIndex];
    WaveSpawnsRemaining = Wave.Count;
    WaveEnemies.Reset();
    bWaveActive = true;
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Wave %d started with %d enemies."), CurrentWaveIndex + 1, Wave.Count);

    // First enemy right away, the rest on the timer
    SpawnWaveEnemy();
    if (WaveSpawnsRemaining > 0)
    {
        GetWorldTimerManager().SetTimer(SpawnTimerHandle, this, &ARavenGameMode::SpawnWaveEnemy, Wave.SpawnInterval, true);
    }

    BroadcastObjective();
}

void ARavenGameMode::SpawnWaveEnemy()
{
    if (bObjectiveWon || bPlayerLost || WaveSpawnsRemaining <= 0 || !DefendWaves.IsValidIndex(CurrentWaveIndex))
    {
        GetWorldTimerManager().ClearTimer(SpawnTimerHandle);
        CheckWaveCleared();
        return;
    }

    // Counted down even if the spawn fails, so a bad spawn can't stall the mission
    WaveSpawnsRemaining--;
    if (WaveSpawnsRemaining <= 0)
    {
        GetWorldTimerManager().ClearTimer(SpawnTimerHandle);
    }

    const FDefendWave& Wave = DefendWaves[CurrentWaveIndex];
    UWorld* World = GetWorld();
    if (Wave.EnemyClass == nullptr || SpawnPoints.Num() == 0 || World == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Wave %d has no Enemy Class or no spawn points."), CurrentWaveIndex + 1);
        CheckWaveCleared();
        return;
    }

    // A random marker far enough from the player. If every marker is too close, the farthest one.
    APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const float MinDistanceSq = FMath::Square(MinSpawnDistanceFromPlayer);
    TArray<AActor*, TInlineAllocator<16>> FarEnough;
    AActor* Farthest = nullptr;
    float FarthestDistanceSq = -1.0f;
    for (AMissionMarker* Point : SpawnPoints)
    {
        if (Point == nullptr)
        {
            continue;
        }

        const float DistanceSq = Player ? FVector::DistSquared(Point->GetActorLocation(), Player->GetActorLocation()) : MAX_flt;
        if (DistanceSq >= MinDistanceSq)
        {
            FarEnough.Add(Point);
        }
        if (DistanceSq > FarthestDistanceSq)
        {
            FarthestDistanceSq = DistanceSq;
            Farthest = Point;
        }
    }

    // Behind the player means nearer this mission's start than they are
    if (bSpawnWavesBehindPlayer && Player && FarEnough.Num() > 0)
    {
        FVector Start = Player->GetActorLocation();
        if (Generator)
        {
            Start = Generator->GetAreaStartLocation(CurrentArea);
        }
        else if (const AActor* PlayerStart = FindPlayerStart(nullptr))
        {
            Start = PlayerStart->GetActorLocation();
        }

        const float PlayerFromStartSq = FVector::DistSquared(Player->GetActorLocation(), Start);
        const TArray<AActor*> Behind = FarEnough.FilterByPredicate([&](const AActor* Point)
            {
                return FVector::DistSquared(Point->GetActorLocation(), Start) < PlayerFromStartSq;
            });
        if (Behind.Num() > 0)
        {
            FarEnough.Reset();
            FarEnough.Append(Behind);
        }
    }

    AActor* Marker = FarEnough.Num() > 0 ? FarEnough[FMath::RandRange(0, FarEnough.Num() - 1)] : Farthest;
    if (FarEnough.Num() == 0)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Every spawn marker is within %.0f of the player. Using the farthest one."), MinSpawnDistanceFromPlayer);
    }

    // Then a random reachable point near the marker
    FVector Location = Marker ? Marker->GetActorLocation() : FVector::ZeroVector;
    if (UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World))
    {
        FNavLocation Point;
        if (NavSys->GetRandomReachablePointInRadius(Location, SpawnScatterRadius, Point))
        {
            Location = Point.Location;
        }
    }

    // Lift by the capsule so the enemy stands on the floor
    const ACharacter* EnemyDefaults = Wave.EnemyClass->GetDefaultObject<ACharacter>();
    if (EnemyDefaults && EnemyDefaults->GetCapsuleComponent())
    {
        Location.Z += EnemyDefaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    }

    // Wave enemies go after the shelter, or the player when there is none
    AActor* Target = Shelter ? Cast<AActor>(Shelter) : Cast<AActor>(Player);
    const FRotator Facing(0.0f, Target ? (Target->GetActorLocation() - Location).Rotation().Yaw : 0.0f, 0.0f);

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

    ABaseEnemy* Enemy = World->SpawnActor<ABaseEnemy>(Wave.EnemyClass, Location, Facing, Params);
    if (Enemy == nullptr)
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Wave enemy failed to spawn."));
        CheckWaveCleared();
        return;
    }

    if (Enemy->GetController() == nullptr)
    {
        Enemy->SpawnDefaultController();
    }

    if (ABaseEnemyController* EnemyAI = Cast<ABaseEnemyController>(Enemy->GetController()))
    {
        // Come back to the shelter after fighting the player
        EnemyAI->SetForcedTarget(Target, Shelter != nullptr);
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("RavenGameMode: Wave enemy has no BaseEnemyController. It will only fight the player."));
    }

    WaveEnemies.Add(Enemy);
    RegisterTarget(Enemy);

    if (UHealthComponent* Health = Enemy->FindComponentByClass<UHealthComponent>())
    {
        Health->OnDeath.AddDynamic(this, &ARavenGameMode::HandleWaveEnemyDeath);
    }
}

void ARavenGameMode::HandleWaveEnemyDeath(float Ratio)
{
    CheckWaveCleared();
}

void ARavenGameMode::CheckWaveCleared()
{
    if (bObjectiveWon || bPlayerLost || !bWaveActive || WaveSpawnsRemaining > 0 || !DefendWaves.IsValidIndex(CurrentWaveIndex))
    {
        return;
    }

    // Anyone in this wave still standing?
    for (const TWeakObjectPtr<ABaseEnemy>& Entry : WaveEnemies)
    {
        const ABaseEnemy* Enemy = Entry.Get();
        if (Enemy == nullptr || Enemy->IsDead())
        {
            continue;
        }
        const UHealthComponent* Health = Enemy->FindComponentByClass<UHealthComponent>();
        if (Health && Health->GetHealthRatio() > 0.0f)
        {
            return;
        }
    }

    bWaveActive = false;
    const FDefendWave& Wave = DefendWaves[CurrentWaveIndex];
    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Wave %d of %d cleared."), CurrentWaveIndex + 1, DefendWaves.Num());

    if (Shelter)
    {
        for (int32 i = 0; i < Wave.StagesBuiltWhenCleared; ++i)
        {
            Shelter->BuildNextStage();
        }
    }

    if (DefendWaves.IsValidIndex(CurrentWaveIndex + 1))
    {
        QueueWave(CurrentWaveIndex + 1);
    }
    else
    {
        bWavesFinished = true;
        UE_LOG(LogTemp, Log, TEXT("RavenGameMode: Every wave cleared.%s"), Shelter ? TEXT(" Shelter established.") : TEXT(""));
        CheckObjective();
    }
}

void ARavenGameMode::HandleShelterDestroyed(AShelter* DestroyedShelter)
{
    if (bObjectiveWon || bPlayerLost)
    {
        return;
    }

    bPlayerLost = true;
    GetWorldTimerManager().ClearTimer(WaveTimerHandle);
    GetWorldTimerManager().ClearTimer(SpawnTimerHandle);
    GetWorldTimerManager().ClearTimer(CountdownTimerHandle);

    UE_LOG(LogTemp, Log, TEXT("RavenGameMode: The shelter was destroyed. Mission failed."));
    ShowLoseScreen();
}

void ARavenGameMode::HandleShelterStageBuilt(AShelter* BuiltShelter, int32 StageIndex)
{
    // Only the first build starts the waves. Later stages come from cleared waves.
    if (CurrentWaveIndex < 0 && !bObjectiveWon && !bPlayerLost)
    {
        QueueWave(0);
    }
}

void ARavenGameMode::HandleShelterHealthChanged(float Ratio)
{
    BroadcastObjective();
}

FText ARavenGameMode::GetDefendObjectiveText() const
{
    if (Shelter == nullptr)
    {
        return FText::GetEmpty();
    }

    // Nothing built and no wave queued: tell the player how to start
    if (Shelter->GetBuiltStages() == 0 && CurrentWaveIndex < 0)
    {
        return ObjectiveShelterStartFormat;
    }

    FFormatNamedArguments Args;
    Args.Add(TEXT("Wave"), CurrentWaveIndex + 1);
    Args.Add(TEXT("Waves"), DefendWaves.Num());
    Args.Add(TEXT("Seconds"), GetSecondsToNextWave());
    Args.Add(TEXT("Remaining"), GetDefendEnemiesRemaining());
    Args.Add(TEXT("Health"), FMath::RoundToInt(Shelter->GetHealthRatio() * 100.0f));
    Args.Add(TEXT("Built"), Shelter->GetBuiltStages());
    Args.Add(TEXT("Stages"), Shelter->GetTotalStages());

    const FText WaveLine = FText::Format(bWaveActive ? ObjectiveWaveActiveFormat : ObjectiveWaveIncomingFormat, Args);
    const FText ShelterLine = FText::Format(ObjectiveShelterStatusFormat, Args);
    return FText::Format(NSLOCTEXT("Objective", "DefendLines", "{0}\n{1}"), WaveLine, ShelterLine);
}

int32 ARavenGameMode::GetDefendEnemiesRemaining() const
{
    int32 Remaining = WaveSpawnsRemaining;
    for (const TWeakObjectPtr<ABaseEnemy>& Entry : WaveEnemies)
    {
        const ABaseEnemy* Enemy = Entry.Get();
        if (Enemy == nullptr || Enemy->IsDead())
        {
            continue;
        }
        const UHealthComponent* Health = Enemy->FindComponentByClass<UHealthComponent>();
        if (Health && Health->GetHealthRatio() > 0.0f)
        {
            Remaining++;
        }
    }
    return Remaining;
}

int32 ARavenGameMode::GetSecondsToNextWave() const
{
    const float SecondsLeft = GetWorldTimerManager().GetTimerRemaining(WaveTimerHandle);
    return FMath::Max(FMath::CeilToInt(SecondsLeft), 0);
}

float ARavenGameMode::GetShelterHealthRatio() const
{
    return Shelter ? Shelter->GetHealthRatio() : 0.0f;
}