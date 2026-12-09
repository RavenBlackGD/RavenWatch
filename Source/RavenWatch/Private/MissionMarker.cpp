// Fill out your copyright notice in the Description page of Project Settings.


#include "MissionMarker.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AMissionMarker::AMissionMarker()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

#if WITH_EDITORONLY_DATA
	Sprite = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (Sprite)
	{
		Sprite->SetupAttachment(SceneRoot);
	}

	Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (Arrow)
	{
		Arrow->SetupAttachment(SceneRoot);
	}
#endif

	// Only a marker, so there's nothing to see, hit or walk around in game
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetCanBeDamaged(false);
}

void AMissionMarker::FindMarkers(const UObject* WorldContextObject, FGameplayTag Tag, TArray<AMissionMarker*>& OutMarkers)
{
	OutMarkers.Reset();

	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (World == nullptr || !Tag.IsValid())
	{
		return;
	}

	for (TActorIterator<AMissionMarker> It(World); It; ++It)
	{
		if (It->MarkerTag.MatchesTag(Tag))
		{
			OutMarkers.Add(*It);
		}
	}

	// Same order every run, so the same seed picks the same markers
	OutMarkers.Sort([](const AMissionMarker& A, const AMissionMarker& B)
		{
			const FVector LocA = A.GetActorLocation();
			const FVector LocB = B.GetActorLocation();
			if (LocA.X != LocB.X)
			{
				return LocA.X < LocB.X;
			}
			if (LocA.Y != LocB.Y)
			{
				return LocA.Y < LocB.Y;
			}
			return LocA.Z < LocB.Z;
		});
}