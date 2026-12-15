// Fill out your copyright notice in the Description page of Project Settings.


#include "WBP_SkillTreeWidget.h"
#include "WBP_ButtonWithText.h"
#include "WBP_SkillTreeNodes.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetTree.h"
#include "BasePlayer.h"
#include "AttributeSystem.h"
#include "AttributeSetBase.h"
#include "PlayerAttributeSet.h"
#include "Tools/PlayerToolBase.h"

void UWBP_SkillTreeWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ResumeButton)
	{
		ResumeButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_SkillTreeWidget::OnResumeClicked);
	}
	if (UnlockButton)
	{
		UnlockButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_SkillTreeWidget::OnUnlockButtonClicked);
	}
	if (ToggleButton)
	{
		ToggleButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_SkillTreeWidget::OnToggleButtonClicked);
	}
	if (ToolOneButton)
	{
		ToolOneButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_SkillTreeWidget::OnToolOneButtonClicked);
	}
	if (ToolTwoButton)
	{
		ToolTwoButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_SkillTreeWidget::OnToolTwoButtonClicked);
	}

	if (ABasePlayer* Player = Cast<ABasePlayer>(GetOwningPlayerPawn()))
	{
		if (UAttributeSystem* AttributeSystem = Player->GetAttributeSystem())
		{
			AttributeSystem->OnAttributeChanged.AddUniqueDynamic(
				this,
				&UWBP_SkillTreeWidget::HandleAttributeChanged);
		}
	}

	RefreshHubIcon();
	RebuildTree();
	RefreshInfoPanel();

	/*if (PauseMusic)
	{
		PauseMusicComponent = UGameplayStatics::SpawnSound2D(this, PauseMusic);
	}

	if (UWorld* World = GetWorld())
	{
		if (ARavenGameMode* GameMode = Cast<ARavenGameMode>(World->GetAuthGameMode()))
		{
			GameMode->SetLevelMusicPaused(true);
		}
	}*/
}

void UWBP_SkillTreeWidget::NativeDestruct()
{
	if (ABasePlayer* Player = Cast<ABasePlayer>(GetOwningPlayerPawn()))
	{
		if (UAttributeSystem* AttributeSystem = Player->GetAttributeSystem())
		{
			AttributeSystem->OnAttributeChanged.RemoveDynamic(
				this,
				&UWBP_SkillTreeWidget::HandleAttributeChanged);
		}
	}

	/*if (PauseMusicComponent)
	{
		PauseMusicComponent->Stop();
	}

	if (UWorld* World = GetWorld())
	{
		if (ARavenGameMode* GameMode = Cast<ARavenGameMode>(World->GetAuthGameMode()))
		{
			GameMode->SetLevelMusicPaused(false);
		}
	}*/

	Super::NativeDestruct();
}

void UWBP_SkillTreeWidget::OnResumeClicked()
{
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->SetPause(false);
		PC->bShowMouseCursor = false;
		FInputModeGameOnly InputMode;
		PC->SetInputMode(InputMode);
	}

	RemoveFromParent();
}

void UWBP_SkillTreeWidget::OnUnlockButtonClicked()
{
	TryUnlockSkill(SelectedSkillID);
	RefreshInfoPanel();
}

void UWBP_SkillTreeWidget::OnToggleButtonClicked()
{
	TryToggleSkill(SelectedSkillID);
	RefreshInfoPanel();
}

void UWBP_SkillTreeWidget::OnToolOneButtonClicked()
{
	OpenEquippedToolSlot(1);
}

void UWBP_SkillTreeWidget::OnToolTwoButtonClicked()
{
	OpenEquippedToolSlot(2);
}

void UWBP_SkillTreeWidget::HandleAttributeChanged(
	UAttributeSetBase* ChangedSet,
	FName AttributeName,
	float OldValue,
	float NewValue)
{
	if (ChangedSet && ChangedSet->IsA(UPlayerAttributeSet::StaticClass()) &&
		AttributeName == GET_MEMBER_NAME_CHECKED(UPlayerAttributeSet, Gold))
	{
		RefreshGoldBalance();
		RefreshInfoPanel();
	}
}

FVector2D UWBP_SkillTreeWidget::PolarToCartesian(float Radius, float AngleDegrees) const
{
	const float Rad = FMath::DegreesToRadians(AngleDegrees);
	return FVector2D(Radius * FMath::Cos(Rad), Radius * FMath::Sin(Rad));
}

bool UWBP_SkillTreeWidget::ArePrerequisitesMet(const FRavenSkillNodeData& Data) const
{
	for (const FName& PrereqID : Data.PrerequisiteSkillIDs)
	{
		const FRavenSpawnedSkillNode* PrereqRef = SpawnedNodes.Find(PrereqID);
		if (!PrereqRef || !PrereqRef->bUnlocked)
		{
			return false;
		}
	}
	return true;
}

void UWBP_SkillTreeWidget::RebuildTree()
{
	if (!NodeCanvas)
	{
		RefreshInfoPanel();
		return;
	}

	// Clear first so a tool with no table never shows the previous tool's tree
	NodeCanvas->ClearChildren();
	SpawnedNodes.Empty();
	LineImages.Reset();

	const UToolUpgradeTreeComponent* UpgradeTree = CurrentTool.IsValid()
		? CurrentTool->GetUpgradeTreeComponent()
		: nullptr;
	if (UpgradeTree == nullptr || !SkillNodeWidgetClass)
	{
		RefreshInfoPanel();
		return;
	}

	const TArray<FToolUpgradeNode>& UpgradeNodes = UpgradeTree->GetUpgradeNodes();

	TMap<FName, FVector2D> NodePositions;
	BuildNodeLayout(UpgradeNodes, NodePositions);
	

	for (const FToolUpgradeNode& UpgradeNode : UpgradeNodes)
	{
		if (UpgradeNode.UpgradeID.IsNone())
		{
			continue;
		}

		const FVector2D* Position = NodePositions.Find(UpgradeNode.UpgradeID);
		if (Position == nullptr)
		{
			continue;
		}

		const FVector2D Offset = *Position;

		FRavenSkillNodeData DisplayData;
		DisplayData.SkillID = UpgradeNode.UpgradeID;
		DisplayData.DisplayName = FText::FromName(UpgradeNode.UpgradeName);
		DisplayData.Description = UpgradeNode.UpgradeDescription;
		DisplayData.GoldCost = UpgradeNode.UpgradeCost;
		DisplayData.PrerequisiteSkillIDs = UpgradeNode.ParentUpgradeIDs;
		DisplayData.IconTexture = UpgradeNode.UpgradeIcon;
		DisplayData.UpgradeType = UpgradeNode.UpgradeType;
		DisplayData.bIsToggleable = UpgradeNode.bIsToggleable;

		UWBP_SkillTreeNodes* NodeWidget =
			CreateWidget<UWBP_SkillTreeNodes>(this, SkillNodeWidgetClass);

		if (!NodeWidget)
		{
			continue;
		}

		NodeWidget->InitializeNode(
			UpgradeNode.UpgradeID,
			UpgradeNode.UpgradeIcon,
			UpgradeNode.UpgradeType,
			UpgradeNode.bIsUnlocked,
			UpgradeNode.bIsToggleable,
			UpgradeNode.bIsActive);

		NodeWidget->OnSkillTreeNodeClicked.AddUniqueDynamic(
			this,
			&UWBP_SkillTreeWidget::HandleSkillTreeNodeClicked);

		UCanvasPanelSlot* PanelSlot =
			NodeCanvas->AddChildToCanvas(NodeWidget);

		if (PanelSlot)
		{
			// Anchor to the canvas center so Offset is measured from the hub.
			PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			PanelSlot->SetPosition(Offset);
			PanelSlot->SetAutoSize(true);
		}

		FRavenSpawnedSkillNode Entry;
		Entry.Data = DisplayData;
		Entry.Widget = NodeWidget;
		Entry.LocalCenterOffset = Offset;
		Entry.bUnlocked = UpgradeNode.bIsUnlocked;
		Entry.bIsActive = UpgradeNode.bIsActive;

		SpawnedNodes.Add(UpgradeNode.UpgradeID, Entry);

		NodeWidget->SetSelected(UpgradeNode.UpgradeID == SelectedSkillID);

		OnSkillNodeInitialized(
			NodeWidget,
			Entry.Data,
			Entry.bUnlocked);
		OnSkillNodeStateChanged(
			NodeWidget,
			UpgradeNode.UpgradeID,
			Entry.bUnlocked);
		OnSkillNodeActivationChanged(
			NodeWidget,
			UpgradeNode.UpgradeID,
			Entry.bIsActive);
		OnSkillNodeVisualStateChanged(
			NodeWidget,
			UpgradeNode.UpgradeID,
			UpgradeNode.UpgradeType,
			Entry.bUnlocked,
			UpgradeNode.bIsToggleable,
			Entry.bIsActive);
	}

	RefreshLines();
	RefreshInfoPanel();
}

bool UWBP_SkillTreeWidget::TryUnlockSkill(FName SkillID)
{
	FRavenSpawnedSkillNode* NodeRef =
		SpawnedNodes.Find(SkillID);

	if (!NodeRef ||
		NodeRef->bUnlocked ||
		!CurrentTool.IsValid())
	{
		return false;
	}

	const UToolUpgradeTreeComponent* UpgradeTree =
		CurrentTool->GetUpgradeTreeComponent();

	const FToolUpgradeNode* UpgradeNode =
		UpgradeTree != nullptr
		? UpgradeTree->GetUpgradeNode(SkillID)
		: nullptr;

	if (UpgradeNode == nullptr ||
		UpgradeNode->bIsUnlocked ||
		!UpgradeTree->CanUnlockUpgrade(SkillID) ||
		!ArePrerequisitesMet(NodeRef->Data))
	{
		return false;
	}

	ABasePlayer* Player = Cast<ABasePlayer>(GetOwningPlayerPawn());
	if (Player == nullptr || UpgradeNode->UpgradeCost < 0 ||
		(UpgradeNode->UpgradeCost > 0 && !Player->TrySpendGold(UpgradeNode->UpgradeCost)))
	{
		return false;
	}

	if (CurrentTool->TryUnlockUpgrade(SkillID) != EToolUpgradeOperationResult::Success)
	{
		if (UpgradeNode->UpgradeCost > 0)
		{
			Player->AddGold(UpgradeNode->UpgradeCost);
		}
		return false;
	}

	CurrentTool->UnlockedSkillIDs.Add(SkillID);

	const FToolUpgradeNode* UpdatedNode =
		CurrentTool->GetUpgradeTreeComponent()
		->GetUpgradeNode(SkillID);

	NodeRef->bUnlocked =
		UpdatedNode != nullptr && UpdatedNode->bIsUnlocked;
	NodeRef->bIsActive =
		UpdatedNode != nullptr && UpdatedNode->bIsActive;

	OnSkillNodeStateChanged(
		NodeRef->Widget,
		SkillID,
		NodeRef->bUnlocked);
	NodeRef->Widget->SetNodeState(
		NodeRef->bUnlocked,
		NodeRef->bIsActive);
	OnSkillNodeVisualStateChanged(
		NodeRef->Widget,
		SkillID,
		NodeRef->Data.UpgradeType,
		NodeRef->bUnlocked,
		NodeRef->Data.bIsToggleable,
		NodeRef->bIsActive);
	OnSkillNodeActivationChanged(
		NodeRef->Widget,
		SkillID,
		NodeRef->bIsActive);

	RefreshLines();
	RefreshGoldBalance();
	RefreshInfoPanel();
	return true;
}

bool UWBP_SkillTreeWidget::TryToggleSkill(FName SkillID)
{
	FRavenSpawnedSkillNode* NodeRef =
		SpawnedNodes.Find(SkillID);

	if (!NodeRef ||
		!NodeRef->bUnlocked ||
		!CurrentTool.IsValid())
	{
		return false;
	}

	const UToolUpgradeTreeComponent* UpgradeTree =
		CurrentTool->GetUpgradeTreeComponent();

	const FToolUpgradeNode* UpgradeNode =
		UpgradeTree != nullptr
		? UpgradeTree->GetUpgradeNode(SkillID)
		: nullptr;

	if (UpgradeNode == nullptr || !UpgradeNode->bIsToggleable)
	{
		return false;
	}

	if (CurrentTool->TryToggleUpgrade(SkillID) !=
		EToolUpgradeOperationResult::Success)
	{
		return false;
	}

	const FToolUpgradeNode* UpdatedNode =
		CurrentTool->GetUpgradeTreeComponent()
		->GetUpgradeNode(SkillID);

	NodeRef->bIsActive =
		UpdatedNode != nullptr && UpdatedNode->bIsActive;

	OnSkillNodeActivationChanged(
		NodeRef->Widget,
		SkillID,
		NodeRef->bIsActive);
	NodeRef->Widget->SetNodeState(
		NodeRef->bUnlocked,
		NodeRef->bIsActive);
	OnSkillNodeVisualStateChanged(
		NodeRef->Widget,
		SkillID,
		NodeRef->Data.UpgradeType,
		NodeRef->bUnlocked,
		NodeRef->Data.bIsToggleable,
		NodeRef->bIsActive);
	RefreshInfoPanel();

	return true;
}

void UWBP_SkillTreeWidget::SelectSkill(FName SkillID)
{
	if (SelectedSkillID == SkillID)
	{
		return;
	}

	if (FRavenSpawnedSkillNode* PreviousNode = SpawnedNodes.Find(SelectedSkillID))
	{
		PreviousNode->Widget->SetSelected(false);
		OnSkillNodeSelectionChanged(
			PreviousNode->Widget,
			SelectedSkillID,
			false);
	}

	SelectedSkillID = SpawnedNodes.Contains(SkillID) ? SkillID : NAME_None;

	if (FRavenSpawnedSkillNode* SelectedNode = SpawnedNodes.Find(SelectedSkillID))
	{
		SelectedNode->Widget->SetSelected(true);
		OnSkillNodeSelectionChanged(
			SelectedNode->Widget,
			SelectedSkillID,
			true);
	}

	RefreshInfoPanel();
}

void UWBP_SkillTreeWidget::OpenEquippedToolSlot(int32 ToolSlotIndex)
{
	if (ABasePlayer* Player = Cast<ABasePlayer>(GetOwningPlayerPawn()))
	{
		SelectedSkillID = NAME_None;
		OpenForEquippedTool(Player->GetEquippedToolForSlot(ToolSlotIndex));
	}
}

void UWBP_SkillTreeWidget::RefreshInfoPanel()
{
	RefreshGoldBalance();

	FRavenSpawnedSkillNode* NodeRef = SpawnedNodes.Find(SelectedSkillID);
	if (NodeRef == nullptr)
	{
		if (CurrentTool.IsValid())
		{
			const FPlayerToolData ToolData = CurrentTool->GetToolData();

			if (SelectedSkillIconImage)
			{
				SelectedSkillIconImage->SetBrush(FSlateBrush());
				if (ToolData.ToolIcon)
				{
					SelectedSkillIconImage->SetBrushFromTexture(
						ToolData.ToolIcon,
						true);
				}
			}

			if (SelectedSkillNameText)
			{
				SelectedSkillNameText->SetText(
					FText::FromName(ToolData.ToolName));
			}

			if (SelectedSkillDescriptionText)
			{
				TArray<FText> DescriptionSections;

				if (!ToolData.ToolDescription.IsEmpty())
				{
					DescriptionSections.Add(ToolData.ToolDescription);
				}

				auto AddAbilitySection =
					[&DescriptionSections](const FToolAbility& Ability)
					{
						TArray<FText> AbilityLines;

						if (!Ability.AbilityName.IsNone())
						{
							AbilityLines.Add(
								FText::FromName(Ability.AbilityName));
						}

						if (!Ability.AbilityDescription.IsEmpty())
						{
							AbilityLines.Add(Ability.AbilityDescription);
						}

						if (AbilityLines.Num() > 0)
						{
							DescriptionSections.Add(FText::Join(
								FText::FromString(TEXT("\n")),
								AbilityLines));
						}
					};

				AddAbilitySection(ToolData.Ability1);
				AddAbilitySection(ToolData.Ability2);

				SelectedSkillDescriptionText->SetText(FText::Join(
					FText::FromString(TEXT("\n\n")),
					DescriptionSections));
			}
		}
		else
		{
			if (SelectedSkillIconImage)
			{
				SelectedSkillIconImage->SetBrush(FSlateBrush());
			}
			if (SelectedSkillNameText)
			{
				SelectedSkillNameText->SetText(FText::GetEmpty());
			}
			if (SelectedSkillDescriptionText)
			{
				SelectedSkillDescriptionText->SetText(FText::GetEmpty());
			}
		}

		if (SelectedSkillCostText)
		{
			SelectedSkillCostText->SetText(FText::GetEmpty());
		}
		if (UnlockButton)
		{
			UnlockButton->SetIsEnabled(false);
		}
		if (ToggleButton)
		{
			ToggleButton->SetIsEnabled(false);
		}
		return;
	}

	if (SelectedSkillIconImage)
	{
		SelectedSkillIconImage->SetBrushFromSoftTexture(NodeRef->Data.IconTexture);
	}
	if (SelectedSkillNameText)
	{
		SelectedSkillNameText->SetText(NodeRef->Data.DisplayName);
	}
	if (SelectedSkillDescriptionText)
	{
		SelectedSkillDescriptionText->SetText(NodeRef->Data.Description);
	}
	if (SelectedSkillCostText)
	{
		SelectedSkillCostText->SetText(FText::Format(
			FText::FromString(TEXT("Cost: {0} Gold")),
			FText::AsNumber(NodeRef->Data.GoldCost)));
	}

	const UToolUpgradeTreeComponent* UpgradeTree = CurrentTool.IsValid()
		? CurrentTool->GetUpgradeTreeComponent()
		: nullptr;
	const FToolUpgradeNode* UpgradeNode = UpgradeTree
		? UpgradeTree->GetUpgradeNode(SelectedSkillID)
		: nullptr;
	ABasePlayer* Player = Cast<ABasePlayer>(GetOwningPlayerPawn());

	if (UnlockButton)
	{
		UnlockButton->SetIsEnabled(
			UpgradeNode != nullptr && !UpgradeNode->bIsUnlocked &&
			UpgradeNode->UpgradeCost >= 0 &&
			UpgradeTree->CanUnlockUpgrade(SelectedSkillID) &&
			ArePrerequisitesMet(NodeRef->Data) && Player != nullptr &&
			Player->GetGold() >= UpgradeNode->UpgradeCost);
	}
	if (ToggleButton)
	{
		const bool bCanToggle = UpgradeNode != nullptr && UpgradeNode->bIsUnlocked &&
			UpgradeNode->bIsToggleable &&
			(UpgradeNode->bIsActive
				? UpgradeTree->CanDeactivateUpgrade(SelectedSkillID)
				: UpgradeTree->CanActivateUpgrade(SelectedSkillID));
		ToggleButton->SetIsEnabled(bCanToggle);
	}
}

void UWBP_SkillTreeWidget::RefreshGoldBalance()
{
	if (GoldBalanceText)
	{
		const ABasePlayer* Player = Cast<ABasePlayer>(GetOwningPlayerPawn());
		GoldBalanceText->SetText(FText::Format(
			FText::FromString(TEXT("Gold: {0}")),
			FText::AsNumber(Player != nullptr ? Player->GetGold() : 0.0f)));
	}
}

void UWBP_SkillTreeWidget::RefreshLines()
{
	for (UImage* Line : LineImages)
	{
		if (Line)
		{
			Line->RemoveFromParent();
		}
	}
	LineImages.Reset();

	if (!NodeCanvas || !WidgetTree)
	{
		return;
	}

	for (const auto& Pair : SpawnedNodes)
	{
		const FRavenSpawnedSkillNode& ChildNode = Pair.Value;

		// A node with no prerequisites connects to the hub
		TArray<FName> Parents = ChildNode.Data.PrerequisiteSkillIDs;
		if (Parents.IsEmpty())
		{
			Parents.Add(NAME_None);
		}

		for (const FName& PrereqID : Parents)
		{
			const FRavenSpawnedSkillNode* ParentNode = SpawnedNodes.Find(PrereqID);
			const FVector2D Start = ParentNode ? ParentNode->LocalCenterOffset : FVector2D::ZeroVector;
			const FVector2D Delta = ChildNode.LocalCenterOffset - Start;
			const bool bPathActive = ChildNode.bUnlocked && (!ParentNode || ParentNode->bUnlocked);

			// Each line is a thin image, rotated to point from parent to child
			UImage* Line = WidgetTree->ConstructWidget<UImage>();
			Line->SetColorAndOpacity(bPathActive ? UnlockedLineColor : LockedLineColor);
			Line->SetVisibility(ESlateVisibility::HitTestInvisible);
			Line->SetRenderTransformPivot(FVector2D(0.f, 0.5f));
			Line->SetRenderTransformAngle(static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X))));

			if (UCanvasPanelSlot* LineSlot = NodeCanvas->AddChildToCanvas(Line))
			{
				LineSlot->SetAnchors(FAnchors(0.5f, 0.5f));
				LineSlot->SetAlignment(FVector2D(0.f, 0.5f));
				LineSlot->SetPosition(Start);
				LineSlot->SetSize(FVector2D(Delta.Size(), LineThickness));
				LineSlot->SetZOrder(-1); // behind the nodes
			}

			LineImages.Add(Line);
		}
	}
}

void UWBP_SkillTreeWidget::RefreshHubIcon()
{
	if (!HubIconImage)
	{
		return;
	}

	UTexture2D* Texture = HubIconTexture.LoadSynchronous();
	HubIconImage->SetVisibility(Texture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);

	if (Texture)
	{
		HubIconImage->SetBrushFromTexture(Texture, true);
	}
}

void UWBP_SkillTreeWidget::ApplyToolSkillTree(TSoftObjectPtr<UTexture2D> NewHubIcon)
{
	HubIconTexture = NewHubIcon;


	RefreshHubIcon();
	RebuildTree();
}

void UWBP_SkillTreeWidget::OpenForEquippedTool(UObject* EquippedTool)
{
	CurrentTool = Cast<APlayerToolBase>(EquippedTool);
	SelectedSkillID = NAME_None;

	if (CurrentTool.IsValid())
	{
		if (SelectedToolNameText)
		{
			SelectedToolNameText->SetText(FText::FromName(CurrentTool->GetToolData().ToolName));
		}
		ApplyToolSkillTree(CurrentTool->GetToolData().ToolIcon);
		return;
	}

	if (SelectedToolNameText)
	{
		SelectedToolNameText->SetText(FText::GetEmpty());
	}
	ApplyToolSkillTree(nullptr);
}

void UWBP_SkillTreeWidget::HandleSkillTreeNodeClicked(FName SkillID)
{
	SelectSkill(SkillID);
}

void UWBP_SkillTreeWidget::BuildNodeLayout(
	const TArray<FToolUpgradeNode>& UpgradeNodes,
	TMap<FName, FVector2D>& OutNodePositions) const
{
	OutNodePositions.Reset();

	TMap<FName, const FToolUpgradeNode*> NodesByID;
	TMap<FName, TArray<FName>> ChildrenByParent;
	TArray<const FToolUpgradeNode*> RootNodes;

	for (const FToolUpgradeNode& Node : UpgradeNodes)
	{
		if (!Node.UpgradeID.IsNone())
		{
			NodesByID.Add(Node.UpgradeID, &Node);
		}
	}

	// Choose the first valid parent for spatial layout.
	// All parents can still be used later when drawing connector lines.
	for (const FToolUpgradeNode& Node : UpgradeNodes)
	{
		if (Node.UpgradeID.IsNone())
		{
			continue;
		}

		FName PrimaryParentID = NAME_None;

		for (const FName& ParentID : Node.ParentUpgradeIDs)
		{
			if (NodesByID.Contains(ParentID))
			{
				PrimaryParentID = ParentID;
				break;
			}
		}

		if (PrimaryParentID.IsNone())
		{
			RootNodes.Add(&Node);
		}
		else
		{
			ChildrenByParent.FindOrAdd(PrimaryParentID).Add(Node.UpgradeID);
		}
	}

	// A valid tree should have roots. Treat every node as a fallback root
	// if the graph is malformed or contains only a cycle.
	if (RootNodes.IsEmpty() && NodesByID.Num() > 0)
	{
		for (const FToolUpgradeNode& Node : UpgradeNodes)
		{
			if (!Node.UpgradeID.IsNone())
			{
				RootNodes.Add(&Node);
			}
		}
	}

	// Generate evenly spaced circular angles, then order them so horizontal
	// directions are assigned to roots first.
	TArray<float> RootAngles;
	for (int32 Index = 0; Index < RootNodes.Num(); ++Index)
	{
		RootAngles.Add(
			360.0f * static_cast<float>(Index) /
			static_cast<float>(RootNodes.Num()));
	}

	RootAngles.Sort([](float A, float B)
		{
			const float HorizontalScoreA = FMath::Abs(
				FMath::Cos(FMath::DegreesToRadians(A)));
			const float HorizontalScoreB = FMath::Abs(
				FMath::Cos(FMath::DegreesToRadians(B)));

			if (!FMath::IsNearlyEqual(HorizontalScoreA, HorizontalScoreB))
			{
				return HorizontalScoreA > HorizontalScoreB;
			}

			return A < B;
		});

	TMap<FName, int32> NodeDepths;
	TMap<FName, float> NodeAngles;
	TArray<FName> PendingNodes;

	for (int32 Index = 0; Index < RootNodes.Num(); ++Index)
	{
		const FToolUpgradeNode* RootNode = RootNodes[Index];

		NodeDepths.Add(RootNode->UpgradeID, 1);
		NodeAngles.Add(RootNode->UpgradeID, RootAngles[Index]);
		PendingNodes.Add(RootNode->UpgradeID);
	}

	int32 PendingIndex = 0;
	while (PendingIndex < PendingNodes.Num())
	{
		const FName ParentID = PendingNodes[PendingIndex++];
		const TArray<FName>* ChildIDs = ChildrenByParent.Find(ParentID);

		if (ChildIDs == nullptr || ChildIDs->Num() == 0)
		{
			continue;
		}

		const int32 ParentDepth = NodeDepths.FindRef(ParentID);
		const float ParentAngle = NodeAngles.FindRef(ParentID);

		const float TotalSpread = FMath::Min(
			MaxBranchSpreadDegrees,
			BranchAngleStepDegrees *
			static_cast<float>(ChildIDs->Num() - 1));

		for (int32 ChildIndex = 0; ChildIndex < ChildIDs->Num(); ++ChildIndex)
		{
			const FName ChildID = (*ChildIDs)[ChildIndex];

			// Prevent duplicate placement and stop a malformed cycle.
			if (NodeDepths.Contains(ChildID))
			{
				continue;
			}

			const float ChildOffset = ChildIDs->Num() > 1
				? -TotalSpread * 0.5f +
				TotalSpread * static_cast<float>(ChildIndex) /
				static_cast<float>(ChildIDs->Num() - 1)
				: 0.0f;

			NodeDepths.Add(ChildID, ParentDepth + 1);
			NodeAngles.Add(ChildID, ParentAngle + ChildOffset);
			PendingNodes.Add(ChildID);
		}
	}

	// Place any nodes not reached from a root as fallback roots.
	// This prevents invalid/malformed graph data from leaving nodes at (0, 0).
	int32 FallbackIndex = 0;
	for (const FToolUpgradeNode& Node : UpgradeNodes)
	{
		if (Node.UpgradeID.IsNone() || NodeDepths.Contains(Node.UpgradeID))
		{
			continue;
		}

		const float FallbackAngle =
			360.0f * static_cast<float>(FallbackIndex++) /
			static_cast<float>(FMath::Max(1, NodesByID.Num()));

		NodeDepths.Add(Node.UpgradeID, 1);
		NodeAngles.Add(Node.UpgradeID, FallbackAngle);
	}

	for (const TPair<FName, int32>& DepthPair : NodeDepths)
	{
		const float Angle = NodeAngles.FindRef(DepthPair.Key);
		const float Radius = FirstRingRadius +
			static_cast<float>(DepthPair.Value - 1) * RingSpacing;

		OutNodePositions.Add(
			DepthPair.Key,
			PolarToCartesian(Radius, Angle));
	}
}
