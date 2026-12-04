// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "LevelChunkCatalog.h"
#include "LevelGenPreset.generated.h"

// A saved set of level generator settings, like a 6x6 downtown grid or the shelter hub.
// Missions pick one, so many missions can share the same kind of map.
UCLASS(BlueprintType)
class RAVENWATCH_API ULevelGenPreset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	// How to build this mission's area. The chunk catalog and loading settings are on the level generator.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Generation, meta = (ShowOnlyInnerProperties))
	FLevelGenSettings Settings;
};