// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MissionDefinition.generated.h"

class AChainGate;
class ARavenGameMode;
class ULevelGenPreset;
class UTexture2D;

// One mission in the selector, with its name, the rules it plays by and the kind of map it builds.
// Keep these in the Missions folder and the selector finds them by itself.
UCLASS(BlueprintType)
class RAVENWATCH_API UMissionDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// Name on the mission button
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Display)
	FText DisplayName;

	// Short briefing under the name
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Display, meta = (MultiLine = "true"))
	FText Description;

	// Picture on the mission button. Can be empty.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Display)
	TSoftObjectPtr<UTexture2D> Icon;

	// Lower numbers are listed first
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Display)
	int32 SortOrder = 0;

	// Off hides this mission from the selector, for missions that aren't ready yet
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Display)
	bool bShowInSelector = true;

	// The rules it plays by, like what wins and loses, waves and ambushes
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Mission)
	TSoftClassPtr<ARavenGameMode> GameMode;

	// The map it builds, from the layout and size to the chunks and what gets spawned
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Mission)
	TObjectPtr<ULevelGenPreset> LevelPreset;

	// 0 picks a new seed every run. Any other number always builds the same level for this mission.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Mission)
	int32 FixedSeed = 0;

	// Once this mission is complete, Next Mission follows in a new area grown onto the same map.
	// Next Mission can chain on again, so any number of missions can share one map.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chain)
	bool bChainNextMission = false;

	// The mission that follows. Its Level Preset builds the next area and its Game Mode's rules take over there.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chain, meta = (EditCondition = "bChainNextMission"))
	TObjectPtr<UMissionDefinition> NextMission;

	// Show a HUD waypoint to the next area's start once this mission is complete
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chain, meta = (EditCondition = "bChainNextMission"))
	bool bShowNextMissionWaypoint = true;

	// The gate from this mission's area into the next. It opens when this mission is complete. Empty uses a plain invisible gate.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Chain, meta = (EditCondition = "bChainNextMission"))
	TSubclassOf<AChainGate> GateClass;

	// The mission that follows this one, or null when chaining is off, Next Mission is empty, or it points at itself
	UMissionDefinition* GetChainedMission() const
	{
		return bChainNextMission && NextMission != this ? NextMission.Get() : nullptr;
	}
};