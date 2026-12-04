// Fill out your copyright notice in the Description page of Project Settings.

#include "WBP_LevelSelect.h"
#include "WBP_ButtonWithText.h"
#include "WBP_MissionEntry.h"
#include "MissionDefinition.h"
#include "CodeGameInstance.h"
#include "Components/PanelWidget.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"

void UWBP_LevelSelect::NativeConstruct()
{
	Super::NativeConstruct();

	// The Mission Selector gives this widget keyboard focus, which needs it to be focusable
	SetIsFocusable(true);

	if (Level1Button)
	{
		Level1Button->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_LevelSelect::OnLevel1Clicked);
	}

	if (Level2Button)
	{
		Level2Button->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_LevelSelect::OnLevel2Clicked);
	}

	if (Level3Button)
	{
		Level3Button->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_LevelSelect::OnLevel3Clicked);
	}

	if (HubButton)
	{
		HubButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_LevelSelect::OnHubClicked);
	}

	if (LeaveMenuButton)
	{
		LeaveMenuButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_LevelSelect::OnLeaveMenuClicked);
	}

	BuildMissionList();
}

void UWBP_LevelSelect::OnLevel1Clicked()
{
	LoadLevelIndex(Level1Index);
}

void UWBP_LevelSelect::OnLevel2Clicked()
{
	LoadLevelIndex(Level2Index);
}

void UWBP_LevelSelect::OnLevel3Clicked()
{
	LoadLevelIndex(Level3Index);
}

void UWBP_LevelSelect::LoadLevelIndex(int32 Index)
{
	if (UWorld* World = GetWorld())
	{
		if (UCodeGameInstance* GameInst = World->GetGameInstance<UCodeGameInstance>())
		{
			GameInst->LoadLevelSafe(Index);
		}
	}
}

// Even though this function is now vestigial, I'm (Deven) leaving it so it doesn't break anything. Will need to come back to this 
// when the mission selector is more fleshed out and we have more levels to select from.
void UWBP_LevelSelect::OnHubClicked()
{

	if (APlayerController* PC = GetOwningPlayer())
	{
		FInputModeGameOnly InputMode;
		PC->SetInputMode(InputMode);

		PC->bShowMouseCursor = false;

		PC->ClientTravel(TEXT("HubLevel"), ETravelType::TRAVEL_Absolute);
	}
}

void UWBP_LevelSelect::OnLeaveMenuClicked()
{
	APlayerController* PlayerController = GetOwningPlayer();
	if (PlayerController)
	{
		FInputModeGameOnly InputMode;
		PlayerController->SetInputMode(InputMode);

		PlayerController->bShowMouseCursor = false;
		PlayerController->SetPause(false);
	}

	RemoveFromParent();

}


void UWBP_LevelSelect::BuildMissionList()
{
	// This menu has no mission list
	if (MissionList == nullptr)
	{
		return;
	}

	if (!MissionEntryClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("WBP_LevelSelect: Mission List is in the menu but Mission Entry Class is empty. Set it on the widget's Class Defaults."));
		return;
	}

	MissionList->ClearChildren();

	// Every Mission asset the Asset Manager found in the Missions folder
	TArray<FAssetData> Found;
	UAssetManager::Get().GetPrimaryAssetDataList(FPrimaryAssetType(UMissionDefinition::StaticClass()->GetFName()), Found);

	TArray<UMissionDefinition*> Missions;
	for (const FAssetData& Data : Found)
	{
		UMissionDefinition* Mission = Cast<UMissionDefinition>(Data.GetAsset());
		if (Mission && Mission->bShowInSelector)
		{
			Missions.Add(Mission);
		}
	}

	// Lower Sort Order first. Ties go by asset name so the list never shuffles.
	Missions.Sort([](const UMissionDefinition& A, const UMissionDefinition& B)
		{
			return A.SortOrder != B.SortOrder ? A.SortOrder < B.SortOrder : A.GetName() < B.GetName();
		});

	UWBP_MissionEntry* FirstEntry = nullptr;
	for (UMissionDefinition* Mission : Missions)
	{
		UWBP_MissionEntry* Entry = CreateWidget<UWBP_MissionEntry>(this, MissionEntryClass);
		if (Entry == nullptr)
		{
			continue;
		}

		Entry->SetMission(Mission);
		Entry->OnMissionClicked.AddUniqueDynamic(this, &UWBP_LevelSelect::OnMissionClicked);
		MissionList->AddChild(Entry);

		if (FirstEntry == nullptr)
		{
			FirstEntry = Entry;
		}
	}

	if (FirstEntry)
	{
		// So a gamepad or keyboard can pick a mission straight away
		FirstEntry->FocusEntry();
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("WBP_LevelSelect: No missions to show. Check the Missions folder and Show In Selector."));
	}
}

void UWBP_LevelSelect::OnMissionClicked(UMissionDefinition* Mission)
{
	if (UCodeGameInstance* GameInst = GetGameInstance<UCodeGameInstance>())
	{
		GameInst->LoadMission(Mission);
	}
}
