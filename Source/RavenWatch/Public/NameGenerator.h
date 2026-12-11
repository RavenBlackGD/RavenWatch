// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "NameGenerator.generated.h"

// Makes names from two lists of parts, like Iron + Warden
UCLASS(BlueprintType)
class RAVENWATCH_API UNameGenerator : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    // The front of each name
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Names)
    TArray<FString> FirstParts;

    // The back of each name
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Names)
    TArray<FString> SecondParts;

    // Share of names written as one word, like Gravefang. The rest keep a space, like Granite Warden.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Names, meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float JoinedChance = 0.25f;

    // Names it skips, with or without the space. Case does not matter.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Names)
    TArray<FString> BlockedNames;

    // A name from the parts. Empty if either list is empty.
    FString MakeName(FRandomStream& Stream) const;
};
