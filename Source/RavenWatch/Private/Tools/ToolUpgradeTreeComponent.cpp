// Fill out your copyright notice in the Description page of Project Settings.


#include "Tools/ToolUpgradeTreeComponent.h"

UToolUpgradeTreeComponent::UToolUpgradeTreeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UToolUpgradeTreeComponent::BeginPlay()
{
	Super::BeginPlay();

	RefreshToggleAvailability();
}

const TArray<FToolUpgradeNode>& UToolUpgradeTreeComponent::GetUpgradeNodes() const
{
	return UpgradeTreeNodes;
}

FToolUpgradeNode* UToolUpgradeTreeComponent::GetUpgradeNode(FName UpgradeID)
{
	for (FToolUpgradeNode& Node : UpgradeTreeNodes)
	{
		if (Node.UpgradeID == UpgradeID)
		{
			return &Node;
		}
	}

	return nullptr;
}

const FToolUpgradeNode* UToolUpgradeTreeComponent::GetUpgradeNode(FName UpgradeID) const
{
	for (const FToolUpgradeNode& Node : UpgradeTreeNodes)
	{
		if (Node.UpgradeID == UpgradeID)
		{
			return &Node;
		}
	}

	return nullptr;
}

bool UToolUpgradeTreeComponent::CanUnlockUpgrade(FName UpgradeID) const
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr ||
		Node->bIsUnlocked)
	{
		return false;
	}

    for (const FName& ParentID : Node->ParentUpgradeIDs)
	{
		if (!IsUpgradeUnlocked(ParentID))
		{
			return false;
		}
	}

	return true;
}

bool UToolUpgradeTreeComponent::CanActivateUpgrade(FName UpgradeID) const
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr ||
		!Node->bIsUnlocked ||
		!Node->bIsToggleable ||
		Node->bIsActive)
	{
		return false;
	}

	if (IsBlockedByActiveIncompatibleUpgrade(UpgradeID))
	{
		return false;
	}

	if (!IsUpgradeGroupAvailable(UpgradeID))
	{
		return false;
	}

	return true;
}

bool UToolUpgradeTreeComponent::CanDeactivateUpgrade(FName UpgradeID) const
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	return Node != nullptr &&
		Node->bIsUnlocked &&
		Node->bIsToggleable &&
		Node->bIsActive;
}

bool UToolUpgradeTreeComponent::IsBlockedByActiveIncompatibleUpgrade(FName UpgradeID) const
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return false;
	}

	for (const FToolUpgradeNode& OtherNode :
		UpgradeTreeNodes)
	{
		if (!OtherNode.bIsActive ||
			OtherNode.UpgradeID == Node->UpgradeID)
		{
			continue;
		}

		const bool bNodeListsOther =
			Node->IncompatibleUpgradeIDs.Contains(
				OtherNode.UpgradeID);

		const bool bOtherListsNode =
			OtherNode.IncompatibleUpgradeIDs.Contains(
				Node->UpgradeID);

		if (bNodeListsOther || bOtherListsNode)
		{
			return true;
		}
	}

	return false;
}

bool UToolUpgradeTreeComponent::IsUpgradeGroupAvailable(FName UpgradeID) const
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return false;
	}

	if (Node->UpgradeGroup == EToolUpgradeGroup::None)
	{
		return true;
	}

	for (const FToolUpgradeNode& OtherNode :
		UpgradeTreeNodes)
	{
		if (OtherNode.UpgradeID != Node->UpgradeID &&
			OtherNode.UpgradeGroup == Node->UpgradeGroup &&
			OtherNode.bIsActive)
		{
			return false;
		}
	}

	return true;
}

bool UToolUpgradeTreeComponent::UnlockUpgrade(FName UpgradeID)
{
	if (!CanUnlockUpgrade(UpgradeID))
	{
		return false;
	}

	FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return false;
	}

	Node->bIsUnlocked = true;

	// All upgrades start active when unlocked unless a
	// toggleable upgrade is blocked by an active conflict.
	Node->bIsActive = true;

	if (Node->bIsToggleable &&
		(IsBlockedByActiveIncompatibleUpgrade(UpgradeID) ||
			!IsUpgradeGroupAvailable(UpgradeID)))
	{
		Node->bIsActive = false;
	}

	RefreshToggleAvailability();

	OnUpgradeNodeStateChanged.Broadcast(
		Node->UpgradeID,
		Node->bIsUnlocked,
		Node->bIsActive);

	return true;
}

bool UToolUpgradeTreeComponent::ActivateUpgrade(FName UpgradeID)
{
	if (!CanActivateUpgrade(UpgradeID))
	{
		return false;
	}

	FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return false;
	}

	Node->bIsActive = true;

	RefreshToggleAvailability();

	OnUpgradeNodeStateChanged.Broadcast(
		Node->UpgradeID,
		Node->bIsUnlocked,
		Node->bIsActive);

	return true;
}

bool UToolUpgradeTreeComponent::DeactivateUpgrade(FName UpgradeID)
{
	if (!CanDeactivateUpgrade(UpgradeID))
	{
		return false;
	}

	FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return false;
	}

	Node->bIsActive = false;

	RefreshToggleAvailability();

	OnUpgradeNodeStateChanged.Broadcast(
		Node->UpgradeID,
		Node->bIsUnlocked,
		Node->bIsActive);

	return true;
}

bool UToolUpgradeTreeComponent::ToggleUpgrade(FName UpgradeID)
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	if (Node == nullptr)
	{
		return false;
	}

	if (Node->bIsActive)
	{
		return DeactivateUpgrade(UpgradeID);
	}

	return ActivateUpgrade(UpgradeID);
}

bool UToolUpgradeTreeComponent::IsUpgradeUnlocked(FName UpgradeID) const
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	return Node != nullptr &&
		Node->bIsUnlocked;
}

bool UToolUpgradeTreeComponent::IsUpgradeActive(FName UpgradeID) const
{
	const FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	return Node != nullptr &&
		Node->bIsActive;
}

bool UToolUpgradeTreeComponent::AddParentRelationship(FName ChildUpgradeID, FName ParentUpgradeID)
{
	if (ChildUpgradeID == ParentUpgradeID)
	{
		return false;
	}

	FToolUpgradeNode* ChildNode =
		GetUpgradeNode(ChildUpgradeID);

	const FToolUpgradeNode* ParentNode =
		GetUpgradeNode(ParentUpgradeID);

	if (ChildNode == nullptr ||
		ParentNode == nullptr)
	{
		return false;
	}

	ChildNode->ParentUpgradeIDs.AddUnique(
		ParentUpgradeID);

	return true;
}

bool UToolUpgradeTreeComponent::AddIncompatibleRelationship(FName UpgradeID, FName IncompatibleUpgradeID)
{
	if (UpgradeID == IncompatibleUpgradeID)
	{
		return false;
	}

	FToolUpgradeNode* Node =
		GetUpgradeNode(UpgradeID);

	FToolUpgradeNode* IncompatibleNode =
		GetUpgradeNode(IncompatibleUpgradeID);

	if (Node == nullptr ||
		IncompatibleNode == nullptr)
	{
		return false;
	}

	Node->IncompatibleUpgradeIDs.AddUnique(
		IncompatibleUpgradeID);

	IncompatibleNode->IncompatibleUpgradeIDs.AddUnique(
		UpgradeID);

	RefreshToggleAvailability();

	return true;
}

bool UToolUpgradeTreeComponent::CreateUpgradeNode(const FToolUpgradeNodeConstructorData& NodeData)
{
    if (NodeData.UpgradeID.IsNone() ||
		NodeData.UpgradeName.IsNone() ||
		GetUpgradeNode(NodeData.UpgradeID) != nullptr)
	{
		return false;
	}

	FToolUpgradeNode NewNode;

	NewNode.UpgradeID = NodeData.UpgradeID;
	NewNode.UpgradeName = NodeData.UpgradeName;
	NewNode.UpgradeDescription =
		NodeData.UpgradeDescription;
	NewNode.UpgradeIcon = NodeData.UpgradeIcon;
	NewNode.UpgradeType = NodeData.UpgradeType;
	NewNode.UpgradeGroup = NodeData.UpgradeGroup;
	NewNode.UpgradeCost = NodeData.UpgradeCost;
	NewNode.ParentUpgradeIDs =
		NodeData.ParentUpgradeIDs;
	NewNode.IncompatibleUpgradeIDs =
		NodeData.IncompatibleUpgradeIDs;
	NewNode.UpgradeModifiers =
		NodeData.UpgradeModifiers;
	NewNode.bIsToggleable =
		NodeData.bIsToggleable;
	NewNode.bIsUnlocked = false;
	NewNode.bIsActive = false;
	NewNode.bCanBeToggled = false;

	UpgradeTreeNodes.Add(NewNode);

	return true;
}

void UToolUpgradeTreeComponent::ClearUpgradeTree()
{
	UpgradeTreeNodes.Empty();
}

void UToolUpgradeTreeComponent::ResetUpgradeState()
{
	for (FToolUpgradeNode& Node : UpgradeTreeNodes)
	{
		const bool bStateChanged =
			Node.bIsUnlocked ||
			Node.bIsActive;

		Node.bIsUnlocked = false;
		Node.bIsActive = false;
		Node.bCanBeToggled = false;

		if (bStateChanged)
		{
			OnUpgradeNodeStateChanged.Broadcast(
				Node.UpgradeID,
				false,
				false);
		}
	}
}

bool UToolUpgradeTreeComponent::ValidateUpgradeTree(TArray<FText>& OutErrors) const
{
	OutErrors.Empty();

   TSet<FName> KnownIDs;

	for (const FToolUpgradeNode& Node : UpgradeTreeNodes)
	{
      if (Node.UpgradeID.IsNone())
		{
			OutErrors.Add(
				FText::FromString(
					TEXT("Upgrade node has an invalid ID.")));
		}
		else if (KnownIDs.Contains(Node.UpgradeID))
		{
			OutErrors.Add(
				FText::FromString(
					TEXT("Upgrade tree contains duplicate IDs.")));
		}
		else
		{
			KnownIDs.Add(Node.UpgradeID);
		}

		if (Node.UpgradeName.IsNone())
		{
			OutErrors.Add(
				FText::FromString(
					TEXT("Upgrade node has no name.")));
		}

		if (Node.UpgradeType != EToolUpgradeType::Capstone &&
			Node.UpgradeGroup != EToolUpgradeGroup::None)
		{
			OutErrors.Add(
				FText::FromString(
					TEXT("Only capstone nodes may use an upgrade group.")));
		}

     for (const FName& ParentID : Node.ParentUpgradeIDs)
		{
			if (ParentID == Node.UpgradeID ||
				GetUpgradeNode(ParentID) == nullptr)
			{
				OutErrors.Add(
					FText::FromString(
						TEXT("Upgrade node has an invalid parent relationship.")));
			}
		}

      for (const FName& IncompatibleID :
			Node.IncompatibleUpgradeIDs)
		{
			if (IncompatibleID == Node.UpgradeID ||
				GetUpgradeNode(IncompatibleID) == nullptr)
			{
				OutErrors.Add(
					FText::FromString(
						TEXT("Upgrade node has an invalid incompatibility relationship.")));
			}
		}
	}

	TFunction<bool(
      FName,
		TSet<FName>&,
		TSet<FName>&)> VisitNode;

	VisitNode =
		[this, &VisitNode](
           FName NodeID,
			TSet<FName>& Visiting,
			TSet<FName>& Visited)
		{
			if (Visiting.Contains(NodeID))
			{
				return false;
			}

			if (Visited.Contains(NodeID))
			{
				return true;
			}

			const FToolUpgradeNode* Node =
				GetUpgradeNode(NodeID);

			// Missing relationships are reported above and
			// are not treated as prerequisite cycles here.
			if (Node == nullptr)
			{
				return true;
			}

			Visiting.Add(NodeID);

            for (const FName& ParentID :
				Node->ParentUpgradeIDs)
			{
				if (!VisitNode(
					ParentID,
					Visiting,
					Visited))
				{
					return false;
				}
			}

			Visiting.Remove(NodeID);
			Visited.Add(NodeID);

			return true;
		};

   TSet<FName> Visiting;
	TSet<FName> Visited;

	for (const FToolUpgradeNode& Node : UpgradeTreeNodes)
	{
		if (!VisitNode(
			Node.UpgradeID,
			Visiting,
			Visited))
		{
			OutErrors.Add(
				FText::FromString(
					TEXT("Upgrade tree contains a prerequisite cycle.")));

			break;
		}
	}

	return OutErrors.Num() == 0;
}

void UToolUpgradeTreeComponent::RefreshToggleAvailability()
{
	for (FToolUpgradeNode& Node : UpgradeTreeNodes)
	{
		if (!Node.bIsUnlocked ||
			!Node.bIsToggleable)
		{
			Node.bCanBeToggled = false;
			continue;
		}

		if (Node.bIsActive)
		{
			// An active toggleable node can always be
			// deactivated.
			Node.bCanBeToggled = true;
			continue;
		}

		Node.bCanBeToggled =
			!IsBlockedByActiveIncompatibleUpgrade(
				Node.UpgradeID) &&
			IsUpgradeGroupAvailable(Node.UpgradeID);
	}
}
