// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "MissionMarker.generated.h"

class UArrowComponent;
class UBillboardComponent;

// A spot in a chunk where a mission can put something, like an enemy spawn, a survivor, a spawner or an exit.
// Hidden in game. The mission decides what, if anything, goes here.
UCLASS()
class RAVENWATCH_API AMissionMarker : public AActor
{
	GENERATED_BODY()

public:
	AMissionMarker();

	// What this spot is for
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Marker, meta = (Categories = "Marker"))
	FGameplayTag MarkerTag;

	// Every marker in the world with this tag or one under it, always in the same order so seeds repeat
	UFUNCTION(BlueprintCallable, Category = Marker, meta = (WorldContext = "WorldContextObject"))
	static void FindMarkers(const UObject* WorldContextObject, FGameplayTag Tag, TArray<AMissionMarker*>& OutMarkers);

protected:
	UPROPERTY(VisibleAnywhere, Category = Marker)
	TObjectPtr<USceneComponent> SceneRoot;

#if WITH_EDITORONLY_DATA
	// Icon so the marker can be seen and clicked in the editor
	UPROPERTY(VisibleAnywhere, Category = Marker)
	TObjectPtr<UBillboardComponent> Sprite;

	// Shows which way the marker faces. Spawned actors can face this way.
	UPROPERTY(VisibleAnywhere, Category = Marker)
	TObjectPtr<UArrowComponent> Arrow;
#endif
};