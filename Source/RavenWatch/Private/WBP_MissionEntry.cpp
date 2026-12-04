// Fill out your copyright notice in the Description page of Project Settings.

#include "WBP_MissionEntry.h"
#include "MissionDefinition.h"
#include "RavenGameMode.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

void UWBP_MissionEntry::SetMission(UMissionDefinition* InMission)
{
    Mission = InMission;
    if (Mission == nullptr)
    {
        return;
    }

    // An empty Display Name shows the asset name, so a missing name is easy to spot
    if (NameText)
    {
        NameText->SetText(Mission->DisplayName.IsEmpty() ? FText::FromString(Mission->GetName()) : Mission->DisplayName);
    }

    if (TypeText)
    {
        TypeText->SetText(BuildTypeText());
    }

    if (DescriptionText)
    {
        DescriptionText->SetText(Mission->Description);
    }

    if (IconImage)
    {
        if (Mission->Icon.IsNull())
        {
            IconImage->SetVisibility(ESlateVisibility::Collapsed);
        }
        else
        {
            // Loads the icon in the background instead of holding every mission's picture in memory
            IconImage->SetBrushFromSoftTexture(Mission->Icon);
            IconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
    }
}

FText UWBP_MissionEntry::BuildTypeText() const
{
    TArray<FText> Types;

    // Stops on a mission seen before, so a chain that loops back still ends
    TSet<const UMissionDefinition*> Seen;
    for (const UMissionDefinition* Step = Mission; Step != nullptr && !Seen.Contains(Step); Step = Step->GetChainedMission())
    {
        Seen.Add(Step);

        const TSubclassOf<ARavenGameMode> Rules = Step->GameMode.LoadSynchronous();
        if (Rules == nullptr)
        {
            continue;
        }

        const EMissionEndRule Rule = Rules->GetDefaultObject<ARavenGameMode>()->GetEndRule();
        Types.Add(StaticEnum<EMissionEndRule>()->GetDisplayNameTextByValue(static_cast<int64>(Rule)));

        // A mission with these rules is always the last one played, whatever comes after it
        if (Rules->GetDefaultObject<ARavenGameMode>()->EndsChain())
        {
            break;
        }
    }

    return FText::Join(ChainSeparator, Types);
}

void UWBP_MissionEntry::FocusEntry()
{
    if (EntryButton)
    {
        EntryButton->SetKeyboardFocus();
    }
}

void UWBP_MissionEntry::NativeConstruct()
{
    Super::NativeConstruct();

    if (EntryButton)
    {
        EntryButton->OnClicked.AddUniqueDynamic(this, &UWBP_MissionEntry::HandleClicked);
    }
}

void UWBP_MissionEntry::NativeDestruct()
{
    if (EntryButton)
    {
        EntryButton->OnClicked.RemoveDynamic(this, &UWBP_MissionEntry::HandleClicked);
    }

    Super::NativeDestruct();
}

void UWBP_MissionEntry::HandleClicked()
{
    if (Mission)
    {
        OnMissionClicked.Broadcast(Mission);
    }
}