// Fill out your copyright notice in the Description page of Project Settings.

#include "WBP_SkillTreeNodes.h"

#include "Components/Button.h"
#include "Components/Image.h"

void UWBP_SkillTreeNodes::NativeConstruct()
{
	Super::NativeConstruct();

	if (NodeButton)
	{
		NodeButton->OnClicked.AddUniqueDynamic(
			this,
			&UWBP_SkillTreeNodes::HandleNodeButtonClicked);
	}

	RefreshVisuals();
}

void UWBP_SkillTreeNodes::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (SelectionHighlightImage && !bHasCachedSelectionHighlightTint)
	{
		SelectionHighlightBaseTint =
			SelectionHighlightImage->GetColorAndOpacity();
		bHasCachedSelectionHighlightTint = true;
	}
}

void UWBP_SkillTreeNodes::InitializeNode(
	FName InSkillID,
	UTexture2D* InUpgradeIcon,
	EToolUpgradeType InUpgradeType,
	bool bInUnlocked,
	bool bInToggleable,
	bool bInActive)
{
	SkillID = InSkillID;
	UpgradeIcon = InUpgradeIcon;
	UpgradeType = InUpgradeType;
	bIsToggleable = bInToggleable;

	SetNodeState(bInUnlocked, bInActive);
}

void UWBP_SkillTreeNodes::SetNodeState(bool bInUnlocked, bool bInActive)
{
	bIsUnlocked = bInUnlocked;
	bIsActive = bInActive;

	RefreshVisuals();
}

void UWBP_SkillTreeNodes::SetSelected(bool bInSelected)
{
	bIsSelected = bInSelected;

	RefreshVisuals();
}

void UWBP_SkillTreeNodes::RefreshVisuals()
{
	UTexture2D* BorderTexture = nullptr;
	UTexture2D* HighlightTexture = nullptr;
	float NodeScale = MinorNodeScale;

	switch (UpgradeType)
	{
	case EToolUpgradeType::Major:
		BorderTexture = MajorTierBorderTexture;
		HighlightTexture = MajorTierHighlightTexture;
		NodeScale = MajorNodeScale;
		break;

	case EToolUpgradeType::Capstone:
		BorderTexture = CapstoneTierBorderTexture;
		HighlightTexture = CapstoneTierHighlightTexture;
		NodeScale = CapstoneNodeScale;
		break;

	case EToolUpgradeType::Minor:
	default:
		BorderTexture = MinorTierBorderTexture;
		HighlightTexture = MinorTierHighlightTexture;
		break;
	}

	const FLinearColor LockedTint(0.35f, 0.35f, 0.35f, 1.0f);
	const FLinearColor FrameTint = bIsUnlocked
		? FLinearColor::White
		: LockedTint;

	if (TierBorderImage)
	{
		if (BorderTexture)
		{
			TierBorderImage->SetBrushFromTexture(BorderTexture, true);
		}

		TierBorderImage->SetColorAndOpacity(FrameTint);
	}

	if (SelectionHighlightImage)
	{
		if (HighlightTexture)
		{
			SelectionHighlightImage->SetBrushFromTexture(
				HighlightTexture,
				true);
		}

		// Keep the authored highlight color; locked state only hides/shows the highlight.
		SelectionHighlightImage->SetColorAndOpacity(SelectionHighlightBaseTint);
		SelectionHighlightImage->SetVisibility(
			bIsSelected && HighlightTexture
			? ESlateVisibility::HitTestInvisible
			: ESlateVisibility::Hidden);
	}

	const FLinearColor IconOffTint(0.1f, 0.1f, 0.1f, 1.0f);

	if (UpgradeIconImage)
	{
		if (UpgradeIcon)
		{
			UpgradeIconImage->SetBrushFromTexture(UpgradeIcon, true);
		}

		const FLinearColor IconTint = !bIsUnlocked
			? LockedTint
			: (bIsToggleable && !bIsActive
				? IconOffTint
				: FLinearColor::White);

		UpgradeIconImage->SetColorAndOpacity(IconTint);
	}

	SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
	SetRenderScale(FVector2D(NodeScale, NodeScale));
}

void UWBP_SkillTreeNodes::HandleNodeButtonClicked()
{
	OnSkillTreeNodeClicked.Broadcast(SkillID);
}