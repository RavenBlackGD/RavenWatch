// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameplayTagContainer.h"
#include "RavenGameMode.generated.h"

class UWBP_EndResults;
class USoundBase;
class UAudioComponent;
class ASurvivor;
class ABaseEnemy;
class AShelter;
class ULevelGenPreset;
class AMissionMarker;
class AProcLevelGenerator;
class UWBP_Dispatcher;
class AChainGate;
class AExitZone;
class UMissionDefinition;
class AHazardZone;
class UDisasterType;

// What has to be done before the level is won
UENUM(BlueprintType)
enum class EMissionEndRule : uint8
{
    // Kill every enemy and spawner. The original rule.
    ClearEnemies        UMETA(DisplayName = "Clear Enemies"),

    // Ends as soon as every survivor has escaped or died
    RescueSurvivors     UMETA(DisplayName = "Rescue Survivors"),

    // Every survivor rescued and every enemy and spawner dead
    RescueAndClear      UMETA(DisplayName = "Rescue and Clear"),

    // Survive every wave in DefendWaves while the shelter is built. Lost if the shelter is destroyed.
    DefendShelter       UMETA(DisplayName = "Establish Shelter"),

    // Reach an exit zone alive. The mission's spawn rules place the zone.
    ReachExit           UMETA(DisplayName = "Reach the Exit"),

    // Stay alive until HoldoutSeconds runs out. DefendWaves, if any, come at the player.
    Survive             UMETA(DisplayName = "Timed Holdout"),

    // The player starts with survivors following them. Lead at least MinSurvivorsSaved into an exit zone. Lost if too many die.
    EscortSurvivors     UMETA(DisplayName = "Escort Survivors"),

    // Every hazard in the area cleared, like fires put out. Survivors, if any, must also be finished with at least MinSurvivorsSaved out.
    ClearHazards        UMETA(DisplayName = "Clear Hazards")
};

// One wave of the Establish Shelter mission
USTRUCT(BlueprintType)
struct FDefendWave
{
    GENERATED_BODY()

    // Enemy Blueprint for this wave
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wave)
    TSubclassOf<ABaseEnemy> EnemyClass;

    // Enemies in this wave
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wave, meta = (ClampMin = "0"))
    int32 Count = 3;

    // Seconds before the wave starts: after the level starts for the first wave, after the last wave is cleared for the rest
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wave, meta = (ClampMin = "0.0"))
    float Delay = 8.0f;

    // Seconds between each enemy appearing
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wave, meta = (ClampMin = "0.1"))
    float SpawnInterval = 1.0f;

    // Shelter stages built when this wave is cleared. 0 means a defend-only wave.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Wave, meta = (ClampMin = "0"))
    int32 StagesBuiltWhenCleared = 1;
};

// Sends the current objective line to the HUD
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FObjectiveChanged, const FText&, ObjectiveText);

// A short message for the HUD to flash, like a survivor dying
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMissionAlert, const FText&, AlertText);


UCLASS()
class RAVENWATCH_API ARavenGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:

    ARavenGameMode();

    // Fires whenever an enemy or survivor count changes
    UPROPERTY(BlueprintAssignable, Category = Objective)
    FObjectiveChanged OnObjectiveChanged;

    // Fires when something the player should notice happens
    UPROPERTY(BlueprintAssignable, Category = Objective)
    FMissionAlert OnMissionAlert;

    // The objective line for the current End Rule and counts
    UFUNCTION(BlueprintPure, Category = Objective)
    FText GetObjectiveText() const;

    UFUNCTION(BlueprintPure, Category = Defend)
    bool IsDefendMission() const { return EndRule == EMissionEndRule::DefendShelter && Shelter != nullptr; }

    // 1-based wave number. 0 before the first wave is queued.
    UFUNCTION(BlueprintPure, Category = Defend)
    int32 GetDefendWaveNumber() const { return CurrentWaveIndex + 1; }

    UFUNCTION(BlueprintPure, Category = Defend)
    int32 GetDefendWaveCount() const { return DefendWaves.Num(); }

    // True while a wave is spawning or being fought, false during the countdown
    UFUNCTION(BlueprintPure, Category = Defend)
    bool IsDefendWaveActive() const { return bWaveActive; }

    // This wave's living enemies plus those still to spawn
    UFUNCTION(BlueprintPure, Category = Defend)
    int32 GetDefendEnemiesRemaining() const;

    // Seconds until the next wave starts. 0 during a wave.
    UFUNCTION(BlueprintPure, Category = Defend)
    int32 GetSecondsToNextWave() const;

    // Shelter health, 0 to 1
    UFUNCTION(BlueprintPure, Category = Defend)
    float GetShelterHealthRatio() const;

    // Counts one living enemy or spawner and listens for its death
    void RegisterTarget(AActor* Target);

    // Drops this actor from the living count. Safe to call again for the same actor.
    void TargetDestroyed(AActor* Target);

    // Pauses or resumes the level music. Called by the pause menu.
    void SetLevelMusicPaused(bool bPaused);

    // Counts one survivor and listens for it escaping or dying
    void RegisterSurvivor(ASurvivor* Survivor);

    // Listens for the player reaching this exit zone. Only Reach the Exit missions use it.
    void RegisterExitZone(AExitZone* Zone);

    // Counts this hazard toward Clear Hazards and listens for it being cleared
    void RegisterHazard(AHazardZone* Hazard);

    // True when the player has a full path to the hazard on the navmesh
    bool CanReachHazard(const AHazardZone& Hazard) const;

    // True when enemies on this mission go after survivors
    bool DoEnemiesHuntSurvivors() const { return bEnemiesHuntSurvivors; }

    // Survivors still in the level and alive, trapped or running
    void GetLivingSurvivors(TArray<ASurvivor*>& OutSurvivors) const;

    // Hazards this mission counts that are still burning
    void GetActiveHazards(TArray<AHazardZone*>& OutHazards) const;

    // Counts the level's enemies, spawners, survivors and player, then starts the objective.
// Runs from BeginPlay, or from the level generator once a generated level is ready.
    UFUNCTION(BlueprintCallable, Category = Objective)
    void StartMission();

    // Level settings to use when no mission picked a preset. Can be empty.
    UFUNCTION(BlueprintPure, Category = Level)
    ULevelGenPreset* GetDefaultLevelPreset() const { return DefaultLevelPreset; }

    // True after a chained mission is won, until the player reaches the next area
    UFUNCTION(BlueprintPure, Category = Chain)
    bool IsWaitingForNextArea() const { return bAwaitingNextArea; }

    // True when no mission can be chained after one played by these rules
    bool EndsChain() const { return bEndsChain; }

    // What wins a mission played by these rules
    EMissionEndRule GetEndRule() const { return EndRule; }

    // Where the HUD's waypoint should point: the next area's start while the player heads there, or the nearest exit zone on a Reach the Exit mission. False when there is no waypoint to show.
    UFUNCTION(BlueprintPure, Category = Objective)
    bool GetWaypoint(FVector& OutLocation) const;

    // Seconds left to hold out on a Timed Holdout mission. 0 on any other mission.
    UFUNCTION(BlueprintPure, Category = Holdout)
    int32 GetHoldoutSecondsLeft() const;

protected:

    virtual void BeginPlay() override;

    // One living target died. Shows the win screen when none remain.
    UFUNCTION()
    void RemoveTarget(float Ratio);

    // Player health hit zero. Shows the lose page.
    UFUNCTION()
    void HandlePlayerDeath(float Ratio);

    // Listens for the player's death. Runs from BeginPlay so a death before the mission starts still loses.
    void BindPlayerDeath();

    // Same results widget the win pickup uses
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Objective)
    TSubclassOf<UWBP_EndResults> EndResultsClass;

    // Flashed on the HUD when a survivor dies. {Left} is survivors still alive and not yet saved.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText SurvivorLostAlertFormat;

    // Living enemies plus living spawners
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Objective)
    int32 LivingTargets;

    // Objective wording. {Remaining} is living enemies plus spawners.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveEnemiesFormat;

    // {Saved} and {Total} are survivor counts
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveRescueFormat;

    // Added after the rescue line once anyone dies. {Lost} is the count.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveLostFormat;

    // Establish Shelter, before the player starts building
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveShelterStartFormat;

    // Establish Shelter, waiting for a wave. {Wave} {Waves} {Seconds}
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveWaveIncomingFormat;

    // Establish Shelter, during a wave. {Wave} {Waves} {Remaining}
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveWaveActiveFormat;

    // Establish Shelter, second line. {Health} is a percent. {Built} {Stages}
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveShelterStatusFormat;


    // Flashed on the HUD when a mission with another chained after it is won. {Mission} is the next mission's name.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText NextAreaAlertFormat;

    // Objective line while heading to the next area. {Mission} is the next mission's name.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveNextAreaFormat;

    // Reach the Exit objective line
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveExitFormat;

    // Clear Hazards objective line. {Cleared} and {Hazards} are hazard counts, so each mission can name its own, like fires or ice.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveHazardsFormat;

    // Clear Hazards objective when there are survivors too. {Hazards} is the line above, {Rescue} the survivor line.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveHazardsAndRescueFormat;

    // Clear Hazards only counts hazards the player can walk to. This is how far round each one to look for ground the player can reach.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective")
    FVector HazardReachExtent;

    // Escort Survivors objective line. {Saved} and {Total} are survivor counts.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveEscortFormat;

    // Timed Holdout objective line. {Time} is the time left as m:ss.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Objective|Text")
    FText ObjectiveHoldoutFormat;

    // The dispatcher's call when a mission starts. Empty skips it.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Dispatcher)
    TSubclassOf<UWBP_Dispatcher> DispatcherClass;

    // Top line of the call. {Disaster} is the name of what hit the city.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Dispatcher)
    FText DispatcherTitleFormat;

    // What the dispatcher tells the player to do. Takes the same values as the objective lines, like {Hazards}, {Total} and {Time}. Empty skips the call.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Dispatcher, meta = (MultiLine = true))
    FText DispatcherOrdersFormat;

    // Stops the game while the call is up
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Dispatcher)
    bool bPauseForDispatcher;

    // Later missions of a chain repeat what hit the city before their orders. Off shows only the orders.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Dispatcher)
    bool bRepeatBriefingInChain;

    // Set to play the call only the first time this run. Calls that share a name count as one. None plays it every time.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Dispatcher)
    FName DispatcherOnceKey;

    // Draw order of the call. Above the HUD (0) so the crosshair stays behind it, below the menus (100).
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Dispatcher)
    int32 DispatcherZOrder;

    // The player reached the next area's start. Starts the next mission.
    UFUNCTION()
    void HandleEnteredNextArea();

    // What wins this level. Make a child Blueprint per mission type and pick it in World Settings.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Objective)
    EMissionEndRule EndRule;

    // A mission with these rules is always the last of a chain. Anything chained after it is left off the map.
    // For rules that need the area's own exit, which turns into the street to the next area when something follows.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Chain)
    bool bEndsChain;

    // Fewest survivors that must escape. Fewer than this when all are finished loses the level.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Objective, meta = (ClampMin = "0"))
    int32 MinSurvivorsSaved;

    // Enemies shoot any survivor they can see, trapped or running, and survivors can be hurt from the start
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Objective)
    bool bEnemiesHuntSurvivors;

    // Shows a HUD waypoint on the nearest exit zone on Reach the Exit, and on Escort Survivors while someone is following
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Objective, meta = (EditCondition = "EndRule == EMissionEndRule::ReachExit || EndRule == EMissionEndRule::EscortSurvivors", EditConditionHides))
    bool bShowExitWaypoint;

    // The survivor Blueprint the player starts with
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Escort, meta = (EditCondition = "EndRule == EMissionEndRule::EscortSurvivors", EditConditionHides))
    TSubclassOf<ASurvivor> EscortSurvivorClass;

    // How many start with the player. Keep it above Min Survivors Saved so a few can be lost.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Escort, meta = (EditCondition = "EndRule == EMissionEndRule::EscortSurvivors", EditConditionHides, ClampMin = "0"))
    int32 EscortSurvivorCount;

    // Survivors appear at a random reachable point this far from the player
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Escort, meta = (EditCondition = "EndRule == EMissionEndRule::EscortSurvivors", EditConditionHides, ClampMin = "0.0"))
    float EscortSpawnRadius;

    // The player stepped into an exit zone
    UFUNCTION()
    void HandleExitReached(AExitZone* Zone);

    // Exit zones the current mission listens to
    TArray<TWeakObjectPtr<AExitZone>> ExitZones;

    // True once the player reached an exit zone on a Reach the Exit mission
    bool bReachedExit;

    // Seconds the player has to stay alive
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Holdout, meta = (EditCondition = "EndRule == EMissionEndRule::Survive", EditConditionHides, ClampMin = "1.0"))
    float HoldoutSeconds;

    // Survivors found at start plus any registered later
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Objective)
    int32 TotalSurvivors;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Objective)
    int32 SurvivorsSaved;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Objective)
    int32 SurvivorsLost;

    // Hazards this mission counts, and how many are cleared
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Objective)
    int32 TotalHazards;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Objective)
    int32 HazardsCleared;

    // Hazards already added to TotalHazards
    TSet<TWeakObjectPtr<AActor>> CountedHazards;

    // A counted hazard was put out or otherwise cleared
    UFUNCTION()
    void HandleHazardCleared(AHazardZone* Hazard);

    // A survivor escaped (true) or died (false)
    UFUNCTION()
    void HandleSurvivorFinished(ASurvivor* Survivor, bool bEscaped);

    // Spawn a few enemies to hunt each survivor after it is freed. Off means survivors run out safely.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Ambush)
    bool bAmbushSurvivors;

    // Enemy that spawns for an ambush
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Ambush, meta = (EditCondition = "bAmbushSurvivors"))
    TSubclassOf<ABaseEnemy> AmbushEnemyClass;

    // Chance each freed survivor gets ambushed. 1 is always.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Ambush, meta = (EditCondition = "bAmbushSurvivors", ClampMin = "0.0", ClampMax = "1.0"))
    float AmbushChance;

    // Fewest enemies per ambush
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Ambush, meta = (EditCondition = "bAmbushSurvivors", ClampMin = "0"))
    int32 AmbushCountMin;

    // Most enemies per ambush
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Ambush, meta = (EditCondition = "bAmbushSurvivors", ClampMin = "0"))
    int32 AmbushCountMax;

    // Seconds after the survivor starts running
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Ambush, meta = (EditCondition = "bAmbushSurvivors", ClampMin = "0.0"))
    float AmbushDelay;

    // How far from the survivor enemies can appear
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Ambush, meta = (EditCondition = "bAmbushSurvivors", ClampMin = "100.0"))
    float AmbushSpawnDistance;

    // A survivor stood up and started running
    UFUNCTION()
    void HandleSurvivorFreed(ASurvivor* Survivor);

    // Establish Shelter waves, fought in order
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Defend)
    TArray<FDefendWave> DefendWaves;

    // Markers where wave enemies appear, like Marker.EnemySpawn
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Defend, meta = (Categories = "Marker"))
    FGameplayTag EnemySpawnTag;

    // Enemies appear at a random reachable point this far from a marker, so a wave doesn't stack up
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Defend, meta = (ClampMin = "0.0"))
    float SpawnScatterRadius;

    // Wave enemies only use spawn markers at least this far from the player, so nothing appears on top of them.
    // If every marker is closer, the farthest one is used.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Defend, meta = (ClampMin = "0.0"))
    float MinSpawnDistanceFromPlayer;

    // Wave enemies prefer markers nearer this mission's start than the player is, so they come from behind.
    // Falls back to any marker when none are behind.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Defend)
    bool bSpawnWavesBehindPlayer;

    // The shelter was destroyed. Shows the lose screen.
    UFUNCTION()
    void HandleShelterDestroyed(AShelter* DestroyedShelter);


    // The first stage was built by the player. Starts the waves.
    UFUNCTION()
    void HandleShelterStageBuilt(AShelter* BuiltShelter, int32 StageIndex);

    // Shelter health went up or down. Refreshes the objective text.
    UFUNCTION()
    void HandleShelterHealthChanged(float Ratio);

    // A wave enemy died. Checks whether the wave is cleared.
    UFUNCTION()
    void HandleWaveEnemyDeath(float Ratio);

    // Music that plays for the whole level. Leave empty to play none.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Audio)
    USoundBase* LevelMusic;

    // Level settings to use when no mission picked a preset, like the shelter hub for the shelter game mode
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = Level)
    TObjectPtr<ULevelGenPreset> DefaultLevelPreset;

private:

    // True after the win screen has been shown
    bool bObjectiveWon;

    // True after the lose screen has been shown
    bool bPlayerLost;

    // True when this level started with at least one target
    bool bTrackingObjective;

    // True once StartMission has run, so it only runs once
    bool bMissionStarted;

    // Actors already added to LivingTargets
    TSet<TWeakObjectPtr<AActor>> CountedTargets;

    // Survivors already added to TotalSurvivors
    TSet<TWeakObjectPtr<AActor>> CountedSurvivors;

    // Applies EndRule and shows the win or lose screen when it is met
    void CheckObjective();

    // Spawns the ambush on a survivor that is still running
    void SpawnAmbush(TWeakObjectPtr<ASurvivor> SurvivorPtr);

    // Sends GetObjectiveText() to OnObjectiveChanged
    void BroadcastObjective();

    // Playing instance of LevelMusic
    UPROPERTY()
    UAudioComponent* LevelMusicComponent;

    // Counts whoever in the set is still alive, then shows the win screen at zero
    void RecountTargets();

    // Creates the results widget and stops the player
    void ShowWinScreen();

    // Same widget as the lose box, left on the lose page
    void ShowLoseScreen();

    // The shelter found at start, Establish Shelter only
    UPROPERTY()
    AShelter* Shelter;

    // Markers with EnemySpawnTag
    UPROPERTY()
    TArray<AMissionMarker*> SpawnPoints;

    // Wave being fought or waited on. -1 before the first.
    int32 CurrentWaveIndex;

    // Enemies of the current wave still to appear
    int32 WaveSpawnsRemaining;

    // True from a wave's first spawn until it is cleared
    bool bWaveActive;

    // True once the last wave is cleared
    bool bWavesFinished;

    // Enemies spawned by the current wave
    TArray<TWeakObjectPtr<ABaseEnemy>> WaveEnemies;

    // Waits out a wave's Delay
    FTimerHandle WaveTimerHandle;

    // Spawns a wave's enemies one at a time
    FTimerHandle SpawnTimerHandle;

    // Refreshes the "next wave in" countdown once a second
    FTimerHandle CountdownTimerHandle;

    // The two Establish Shelter objective lines
    FText GetDefendObjectiveText() const;

    // Finds the shelter and spawn markers, then queues the first wave
    void StartDefend();

    // Starts the delay before a wave
    void QueueWave(int32 WaveIndex);

    // Starts spawning the current wave
    void BeginWave();

    // Spawns one enemy of the current wave
    void SpawnWaveEnemy();

    // Builds stages and queues the next wave once every enemy of this one is dead
    void CheckWaveCleared();

    // Finds this area's wave spawn markers. False when there are none or no waves are set.
    bool FindWaveSpawnPoints();

    // Stops the waves and anything still waiting to spawn
    void StopWaves();

    // Starts DefendWaves without a shelter, if the game mode has any. Wave enemies go after the player.
    void StartWaves();

    // Starts the holdout clock and the waves, if the game mode has any
    void StartHoldout();

    // True while a freed survivor is following the player
    bool IsAnyoneFollowing() const;

    // Spawns the Escort survivors around the player, already following
    void SpawnEscortSurvivors();

    // The holdout clock ran out with the player alive
    void HandleHoldoutFinished();

    // Ends the holdout
    FTimerHandle HoldoutTimerHandle;

    // Refreshes the holdout time on the HUD once a second
    FTimerHandle HoldoutTickHandle;

    // True once the holdout clock ran out
    bool bHoldoutDone;


    // Finds the mission after the current one, its rules and the gate into its area, when the generator built one
    void SetUpChain();

    // Opens the way to the next mission instead of winning. False when no chain is waiting.
    bool HandOffToNextMission();

    // Takes the rules from another game mode's defaults
    void CopyRulesFrom(const ARavenGameMode* Rules);

    // Checks the counts and starts the End Rule. Used by every mission of a chain.
    void BeginObjective();

    // The values the objective lines and the dispatcher's orders are filled from
    FFormatNamedArguments GetObjectiveArgs() const;

    // Puts up the dispatcher's call for the mission that just began
    void ShowDispatcher();

    // The disaster's briefing with its names filled in
    FText GetBriefingText(const UDisasterType& Disaster) const;

    UFUNCTION()
    void HandleDispatcherClosed();

    // True if the actor is in the area the current mission plays in. Always true without a chain.
    bool IsInCurrentArea(const AActor* Actor) const;

    UPROPERTY()
    TObjectPtr<AProcLevelGenerator> Generator;

    UPROPERTY()
    TObjectPtr<AChainGate> ChainGate;

    // The mission that follows this one
    UPROPERTY()
    TObjectPtr<UMissionDefinition> NextMission;

    // The next mission's game mode. Its defaults become the rules in the next area.
    UPROPERTY()
    TSubclassOf<ARavenGameMode> NextRules;

    // A next area is set up and the current mission is still being played
    bool bChainPending;

    // The current mission is won and the player hasn't reached the next area yet
    bool bAwaitingNextArea;

    // Copied from the current mission's Show Next Mission Waypoint
    bool bShowNextAreaWaypoint;

    // The area the current mission plays in. Starts at 0 and goes up by one each time the next mission starts.
    int32 CurrentArea;

};