// Fill out your copyright notice in the Description page of Project Settings.


#include "LevelChunkCatalog.h"
#include "MissionMarker.h"
#include "Engine/Level.h"
#include "Engine/World.h"

void ULevelChunkCatalog::RefreshMarkerCounts()
{
#if WITH_EDITOR
    int32 Total = 0;

    for (int32 Index = 0; Index < Chunks.Num(); ++Index)
    {
        FLevelChunk& Chunk = Chunks[Index];
        Chunk.MarkerCounts.Reset();

        // Loads the chunk's map without opening it. Markers are saved inside the map, so they come with it.
        const UWorld* World = Chunk.Level.LoadSynchronous();
        if (World == nullptr || World->PersistentLevel == nullptr)
        {
            UE_LOG(LogTemp, Warning, TEXT("LevelChunkCatalog: Chunk %d has no map set. Nothing counted."), Index);
            continue;
        }

        for (const AActor* Actor : World->PersistentLevel->Actors)
        {
            const AMissionMarker* Marker = Cast<AMissionMarker>(Actor);
            if (Marker && Marker->MarkerTag.IsValid())
            {
                ++Chunk.MarkerCounts.FindOrAdd(Marker->MarkerTag);
                ++Total;
            }
        }

        FString Counts;
        for (const TPair<FGameplayTag, int32>& Pair : Chunk.MarkerCounts)
        {
            Counts += FString::Printf(TEXT(" %s=%d"), *Pair.Key.ToString(), Pair.Value);
        }
        UE_LOG(LogTemp, Log, TEXT("LevelChunkCatalog: %d %s:%s"), Index, *World->GetName(), Counts.IsEmpty() ? TEXT(" no markers") : *Counts);
    }

    MarkPackageDirty();
    UE_LOG(LogTemp, Log, TEXT("LevelChunkCatalog: Counted %d markers in %d chunks. Save the catalog to keep them."), Total, Chunks.Num());
#endif
}