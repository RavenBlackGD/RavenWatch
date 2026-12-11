// Fill out your copyright notice in the Description page of Project Settings.

#include "NameGenerator.h"

FString UNameGenerator::MakeName(FRandomStream& Stream) const
{
    if (FirstParts.Num() == 0 || SecondParts.Num() == 0)
    {
        return FString();
    }

    // A few tries to get past blocked names and the same word twice
    FString Name;
    for (int32 Try = 0; Try < 10; ++Try)
    {
        const FString& First = FirstParts[Stream.RandRange(0, FirstParts.Num() - 1)];
        const FString& Second = SecondParts[Stream.RandRange(0, SecondParts.Num() - 1)];
        Name = Stream.FRand() < JoinedChance ? First + Second.ToLower() : First + TEXT(" ") + Second;

        const FString Key = First + Second;
        const bool bBlocked = First.Equals(Second, ESearchCase::IgnoreCase) || BlockedNames.ContainsByPredicate([&Key](const FString& Blocked)
        {
            return Blocked.Replace(TEXT(" "), TEXT("")).Equals(Key, ESearchCase::IgnoreCase);
        });
        if (!bBlocked)
        {
            break;
        }
    }
    return Name;
}
