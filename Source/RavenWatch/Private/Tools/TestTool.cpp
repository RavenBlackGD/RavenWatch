// Fill out your copyright notice in the Description page of Project Settings.


#include "Tools/TestTool.h"
#include "AttributeEffectComponent.h"
#include "AttributeEffectDefinitions.h"
#include "AttributeSystemInterface.h"
#include "CombatAttributeSet.h"

ATestTool::ATestTool()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ATestTool::InitializeTool()
{
	// For concrete tools, we can set the values for the data in the editor.
	// Doing it in code is functional if done as follows, but changes should be made in the editor for concrete tools, 
	// including the tool icon and ability icons.
	if (ToolData.ToolName.IsNone())
	{
		ToolData.ToolName = FName(TEXT("Test Tool"));
	}

	if (ToolData.ToolDescription.IsEmpty())
	{
		ToolData.ToolDescription =
			FText::FromString(TEXT("A test tool for demonstration purposes."));
	}

	if (ToolData.Ability1.AbilityName.IsNone())
	{
		ToolData.Ability1.AbilityName = FName(TEXT("Test Ability 1"));
	}

	if (ToolData.Ability1.AbilityDescription.IsEmpty())
	{
		ToolData.Ability1.AbilityDescription =
			FText::FromString(TEXT("This is the first test ability."));
	}

	if (ToolData.Ability2.AbilityName.IsNone())
	{
		ToolData.Ability2.AbilityName = FName(TEXT("Test Ability 2"));
	}

	if (ToolData.Ability2.AbilityDescription.IsEmpty())
	{
		ToolData.Ability2.AbilityDescription =
			FText::FromString(TEXT("This is the second test ability."));
	}

	if (UToolAttributeSet* AbilityOneAttributes = GetAbilityAttributes(1))
	{
		AbilityOneAttributes->ManaCost.Initialize(10.0f);
		AbilityOneAttributes->CooldownTime.Initialize(1.0f);
		AbilityOneAttributes->AbilityDamage.Initialize(20.0f);
	}

	if (UToolAttributeSet* AbilityTwoAttributes = GetAbilityAttributes(2))
	{
		AbilityTwoAttributes->ManaCost.Initialize(25.0f);
		AbilityTwoAttributes->CooldownTime.Initialize(3.0f);
		AbilityTwoAttributes->AbilityDamage.Initialize(50.0f);
	}
}

void ATestTool::BuildUpgradeTree()
{
	const auto MakePercentModifier =
		[](FName AttributeName, float Percent)
		{
			FAttributeModifier Modifier;
			Modifier.AttributeSetClass =
				UCombatAttributeSet::StaticClass();
			Modifier.AttributeName = AttributeName;
			Modifier.Operation =
				EAttributeModifierOperation::Multiply;
			Modifier.Magnitude = Percent;
			return Modifier;
		};

	const FName CoreCalibrationID(TEXT("TestCoreCalibration"));
	const FName DamageTuningID(TEXT("TestDamageTuning"));
	const FName RapidCycleID(TEXT("TestRapidCycle"));
	const FName HeavyImpactID(TEXT("TestHeavyImpact"));
	const FName PrecisionCastID(TEXT("TestPrecisionCast"));
	const FName OverchargedCastID(TEXT("TestOverchargedCast"));
	const FName WideFieldID(TEXT("TestWideField"));
	const FName FocusedFieldID(TEXT("TestFocusedField"));

	FToolUpgradeNodeConstructorData CoreCalibration;
	CoreCalibration.UpgradeID = CoreCalibrationID;
	CoreCalibration.UpgradeName = CoreCalibrationID;
	CoreCalibration.UpgradeDescription =
		FText::FromString(TEXT("A basic tool calibration upgrade."));
	CoreCalibration.UpgradeType = EToolUpgradeType::Minor;
	CoreCalibration.UpgradeCost = 10;
	CoreCalibration.UpgradeModifiers.Add(
		MakePercentModifier(
			GET_MEMBER_NAME_CHECKED(
				UCombatAttributeSet,
				MovementSpeed),
			15.0f));
	AddUpgradeNode(CoreCalibration);

	FToolUpgradeNodeConstructorData DamageTuning;
	DamageTuning.UpgradeID = DamageTuningID;
	DamageTuning.UpgradeName = DamageTuningID;
	DamageTuning.UpgradeDescription =
		FText::FromString(
			TEXT("Improves damage and attack speed."));
	DamageTuning.UpgradeType = EToolUpgradeType::Minor;
	DamageTuning.UpgradeCost = 15;
	DamageTuning.ParentUpgradeIDs.Add(CoreCalibrationID);
	DamageTuning.UpgradeModifiers.Add(
		MakePercentModifier(
			GET_MEMBER_NAME_CHECKED(
				UCombatAttributeSet,
				DamageAmount),
			10.0f));
	DamageTuning.UpgradeModifiers.Add(
		MakePercentModifier(
			GET_MEMBER_NAME_CHECKED(
				UCombatAttributeSet,
				AttackSpeed),
			10.0f));
	AddUpgradeNode(DamageTuning);

	FToolUpgradeNodeConstructorData RapidCycle;
	RapidCycle.UpgradeID = RapidCycleID;
	RapidCycle.UpgradeName = RapidCycleID;
	RapidCycle.UpgradeDescription =
		FText::FromString(TEXT("Enables a faster operating mode."));
	RapidCycle.UpgradeType = EToolUpgradeType::Major;
	RapidCycle.UpgradeCost = 20;
	RapidCycle.bIsToggleable = true;
	RapidCycle.UpgradeModifiers.Add(
		MakePercentModifier(
			GET_MEMBER_NAME_CHECKED(
				UCombatAttributeSet,
				AttackSpeed),
			25.0f));
	RapidCycle.ParentUpgradeIDs.Add(CoreCalibrationID);
	RapidCycle.IncompatibleUpgradeIDs.Add(HeavyImpactID);
	AddUpgradeNode(RapidCycle);

	FToolUpgradeNodeConstructorData HeavyImpact;
	HeavyImpact.UpgradeID = HeavyImpactID;
	HeavyImpact.UpgradeName = HeavyImpactID;
	HeavyImpact.UpgradeDescription =
		FText::FromString(TEXT("Enables a slower, heavier operating mode."));
	HeavyImpact.UpgradeType = EToolUpgradeType::Major;
	HeavyImpact.UpgradeCost = 20;
	HeavyImpact.bIsToggleable = true;
	HeavyImpact.UpgradeModifiers.Add(
		MakePercentModifier(
			GET_MEMBER_NAME_CHECKED(
				UCombatAttributeSet,
				DamageAmount),
			25.0f));
	HeavyImpact.ParentUpgradeIDs.Add(CoreCalibrationID);
	HeavyImpact.IncompatibleUpgradeIDs.Add(RapidCycleID);
	AddUpgradeNode(HeavyImpact);

	FToolUpgradeNodeConstructorData PrecisionCast;
	PrecisionCast.UpgradeID = PrecisionCastID;
	PrecisionCast.UpgradeName = PrecisionCastID;
	PrecisionCast.UpgradeDescription =
		FText::FromString(TEXT("Adds a focused effect to ability one."));
	PrecisionCast.UpgradeType = EToolUpgradeType::Capstone;
	PrecisionCast.UpgradeGroup = EToolUpgradeGroup::AbilityOneCapstone;
	PrecisionCast.UpgradeCost = 3;
	PrecisionCast.bIsToggleable = true;
	PrecisionCast.ParentUpgradeIDs.Add(DamageTuningID);
	AddUpgradeNode(PrecisionCast);

	FToolUpgradeNodeConstructorData OverchargedCast;
	OverchargedCast.UpgradeID = OverchargedCastID;
	OverchargedCast.UpgradeName = OverchargedCastID;
	OverchargedCast.UpgradeDescription =
		FText::FromString(TEXT("Adds a stronger effect to ability one."));
	OverchargedCast.UpgradeType = EToolUpgradeType::Capstone;
	OverchargedCast.UpgradeGroup = EToolUpgradeGroup::AbilityOneCapstone;
	OverchargedCast.UpgradeCost = 3;
	OverchargedCast.bIsToggleable = true;
	OverchargedCast.ParentUpgradeIDs.Add(DamageTuningID);
	AddUpgradeNode(OverchargedCast);

	FToolUpgradeNodeConstructorData WideField;
	WideField.UpgradeID = WideFieldID;
	WideField.UpgradeName = WideFieldID;
	WideField.UpgradeDescription =
		FText::FromString(TEXT("Expands the area of ability two."));
	WideField.UpgradeType = EToolUpgradeType::Capstone;
	WideField.UpgradeGroup = EToolUpgradeGroup::AbilityTwoCapstone;
	WideField.UpgradeCost = 3;
	WideField.bIsToggleable = true;
	WideField.ParentUpgradeIDs.Add(DamageTuningID);
	AddUpgradeNode(WideField);

	FToolUpgradeNodeConstructorData FocusedField;
	FocusedField.UpgradeID = FocusedFieldID;
	FocusedField.UpgradeName = FocusedFieldID;
	FocusedField.UpgradeDescription =
		FText::FromString(TEXT("Concentrates the effect of ability two."));
	FocusedField.UpgradeType = EToolUpgradeType::Capstone;
	FocusedField.UpgradeGroup = EToolUpgradeGroup::AbilityTwoCapstone;
	FocusedField.UpgradeCost = 3;
	FocusedField.bIsToggleable = true;
	FocusedField.ParentUpgradeIDs.Add(DamageTuningID);
	AddUpgradeNode(FocusedField);
}

void ATestTool::ActivateAbility(int32 AbilityIndex)
{
	UToolAttributeSet* Attributes = GetAbilityAttributes(AbilityIndex);

	if (Attributes == nullptr)
	{
		return;
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("Activated %s ability. Mana cost: %.2f, damage: %.2f"),
		*GetAbilityData(AbilityIndex).AbilityName.ToString(),
		Attributes->ManaCost.GetCurrentValue(),
		Attributes->AbilityDamage.GetCurrentValue());

	// Add the ability's effect, projectile, trace, or gameplay effect here.
}

void ATestTool::BeginPlay()
{
	Super::BeginPlay();
	InitializeTool();
}

void ATestTool::OnUpgradeStateChanged(
	const FToolUpgradeNode& Node,
	bool bIsUnlocked,
	bool bIsActive)
{
	Super::OnUpgradeStateChanged(Node, bIsUnlocked, bIsActive);

	if (Node.UpgradeType == EToolUpgradeType::Minor)
	{
		return;
	}

	const TCHAR* StateText =
		!bIsUnlocked
			? TEXT("locked")
			: bIsActive
				? TEXT("active")
				: TEXT("unlocked, inactive");

	UE_LOG(
		LogTemp,
		Log,
		TEXT("TestTool upgrade %s: %s"),
		*Node.UpgradeID.ToString(),
		StateText);
}
