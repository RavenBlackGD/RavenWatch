// Fill out your copyright notice in the Description page of Project Settings.


#include "WBP_SkillTreeWidget.h"
#include "WBP_ButtonWithText.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Blueprint/WidgetTree.h"
#include "Tools/PlayerToolBase.h"

void UWBP_SkillTreeWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ResumeButton)
	{
		ResumeButton->WidgetClickResponceEvent.AddUniqueDynamic(this, &UWBP_SkillTreeWidget::OnResumeClicked);
	}

	RefreshHubIcon();
	RebuildTree();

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
		return;
	}

	// Clear first so a tool with no table never shows the previous tool's tree
	NodeCanvas->ClearChildren();
	SpawnedNodes.Empty();
	LineImages.Reset();

	if (!SkillDataTable || !SkillNodeWidgetClass)
	{
		return;
	}

	static const FString ContextString(TEXT("RavenSkillTree"));
	TArray<FRavenSkillNodeData*> AllRows;
	SkillDataTable->GetAllRows<FRavenSkillNodeData>(ContextString, AllRows);

	for (const FRavenSkillNodeData* Row : AllRows)
	{
        if (!Row || Row->SkillID.IsNone())
		{
			continue;
		}

		FRavenSkillNodeData DisplayData = *Row;
		const FToolUpgradeNode* UpgradeNode = nullptr;

		if (CurrentTool.IsValid())
		{
			const UToolUpgradeTreeComponent* UpgradeTree =
				CurrentTool->GetUpgradeTreeComponent();

			UpgradeNode = UpgradeTree != nullptr
				? UpgradeTree->GetUpgradeNode(Row->SkillID)
				: nullptr;

			if (UpgradeNode == nullptr)
			{
				UE_LOG(
					LogTemp,
					Warning,
					TEXT("Skill DataTable row %s has no matching tool upgrade node."),
					*Row->SkillID.ToString());
				continue;
			}

			DisplayData.SPCost = UpgradeNode->UpgradeCost;
			DisplayData.PrerequisiteSkillIDs =
				UpgradeNode->ParentUpgradeIDs;
		}

		UUserWidget* NodeWidget =
			CreateWidget<UUserWidget>(this, SkillNodeWidgetClass);

		if (!NodeWidget)
		{
			continue;
		}

		const FVector2D Offset =
			PolarToCartesian(Row->Radius, Row->AngleDegrees);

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
		Entry.bUnlocked =
			UpgradeNode != nullptr && UpgradeNode->bIsUnlocked;
		Entry.bIsActive =
			UpgradeNode != nullptr && UpgradeNode->bIsActive;

		SpawnedNodes.Add(Row->SkillID, Entry);
		OnSkillNodeInitialized(
			NodeWidget,
			Entry.Data,
			Entry.bUnlocked);
		OnSkillNodeStateChanged(
			NodeWidget,
			Row->SkillID,
			Entry.bUnlocked);
		OnSkillNodeActivationChanged(
			NodeWidget,
			Row->SkillID,
			Entry.bIsActive);
	}

	RefreshLines();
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
		AvailableSP < UpgradeNode->UpgradeCost ||
		!ArePrerequisitesMet(NodeRef->Data))
	{
		return false;
	}

	if (CurrentTool->TryUnlockUpgrade(SkillID) !=
		EToolUpgradeOperationResult::Success)
	{
		return false;
	}

	AvailableSP -= UpgradeNode->UpgradeCost;
	CurrentTool->SkillPoints = AvailableSP;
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
	OnSkillNodeActivationChanged(
		NodeRef->Widget,
		SkillID,
		NodeRef->bIsActive);

	RefreshLines();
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

	return true;
}

void UWBP_SkillTreeWidget::ResetTree(int32 RefundedSP)
{
	if (CurrentTool.IsValid())
	{
		CurrentTool->SkillPoints = RefundedSP;
		CurrentTool->UnlockedSkillIDs.Empty();
	}

	AvailableSP = RefundedSP;
	for (auto& Pair : SpawnedNodes)
	{
		Pair.Value.bUnlocked = false;
		OnSkillNodeStateChanged(Pair.Value.Widget, Pair.Key, false);
	}

	RefreshLines();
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

void UWBP_SkillTreeWidget::ApplyToolSkillTree(UDataTable* NewSkillDataTable, TSoftObjectPtr<UTexture2D> NewHubIcon)
{
	SkillDataTable = NewSkillDataTable;
	HubIconTexture = NewHubIcon;

	RefreshHubIcon();
	RebuildTree();
}

void UWBP_SkillTreeWidget::OpenForEquippedTool(UObject* EquippedTool)
{
	CurrentTool = Cast<APlayerToolBase>(EquippedTool);

	if (CurrentTool.IsValid())
	{
		AvailableSP = CurrentTool->SkillPoints;
		ApplyToolSkillTree(CurrentTool->GetSkillTreeDataTable(), CurrentTool->GetSkillTreeHubIcon());
		return;
	}

	AvailableSP = 0;
	ApplyToolSkillTree(nullptr, nullptr);
}