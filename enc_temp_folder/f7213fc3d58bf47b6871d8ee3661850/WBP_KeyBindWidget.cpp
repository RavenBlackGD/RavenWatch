#include "WBP_KeyBindWidget.h"
//#include "KeyIconSetCode.h"
#include "Components/InputKeySelector.h"
#include "Components/Image.h"
#include "Engine/LocalPlayer.h"
#include "Engine/Texture2D.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "UserSettings/EnhancedInputUserSettings.h"

void UWBP_KeyBindWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!KeySelector)
	{
		return;
	}

	KeySelector->SetAllowModifierKeys(false);
	KeySelector->SetAllowGamepadKeys(false);
	KeySelector->SetKeySelectionText(FText::FromString(TEXT("...")));
	KeySelector->OnKeySelected.AddUniqueDynamic(this, &UWBP_KeyBindWidget::HandleKeySelected);
	KeySelector->OnIsSelectingKeyChanged.AddUniqueDynamic(this, &UWBP_KeyBindWidget::HandleSelectingChanged);

	if (UEnhancedInputUserSettings* Settings = GetInputSettings())
	{
		// Registering here lets the menu work even with no player pawn (main menu)
		if (MappingContext)
		{
			Settings->RegisterInputMappingContext(MappingContext);
		}
		Settings->OnSettingsChanged.AddUniqueDynamic(this, &UWBP_KeyBindWidget::HandleSettingsChanged);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("KeyBind: No input user settings. Enable them in Project Settings > Enhanced Input."));
	}

	RefreshDisplay();
}

void UWBP_KeyBindWidget::NativeDestruct()
{
	if (UEnhancedInputUserSettings* Settings = GetInputSettings())
	{
		Settings->OnSettingsChanged.RemoveDynamic(this, &UWBP_KeyBindWidget::HandleSettingsChanged);
	}

	Super::NativeDestruct();
}

UEnhancedInputUserSettings* UWBP_KeyBindWidget::GetInputSettings() const
{
	if (const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (const UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
		{
			return Subsystem->GetUserSettings();
		}
	}
	return nullptr;
}

FKey UWBP_KeyBindWidget::GetCurrentKey() const
{
	if (const UEnhancedInputUserSettings* Settings = GetInputSettings())
	{
		if (const FPlayerKeyMapping* Mapping = Settings->FindCurrentMappingForSlot(MappingName, EPlayerMappableKeySlot::First))
		{
			return Mapping->GetCurrentKey();
		}
	}
	return EKeys::Invalid;
}

void UWBP_KeyBindWidget::RefreshDisplay()
{
	if (!KeySelector)
	{
		return;
	}

	const FKey Key = GetCurrentKey();

	bRefreshing = true;
	KeySelector->SetSelectedKey(FInputChord(Key));
	bRefreshing = false;

	UpdateIcon(Key);
}

void UWBP_KeyBindWidget::UpdateIcon(const FKey& Key)
{
	UTexture2D* Texture = nullptr;
	/*if (IconSet)
	{
		Texture = IconSet->Icons.FindRef(Key);
	}*/

	// Show the icon if there is one, otherwise fall back to the key's name
	const bool bShowIcon = KeyIcon && Texture && !KeySelector->GetIsSelectingKey();

	if (KeyIcon)
	{
		if (bShowIcon)
		{
			KeyIcon->SetBrushFromTexture(Texture, false);
		}
		KeyIcon->SetVisibility(bShowIcon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	KeySelector->SetTextBlockVisibility(bShowIcon ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
}

void UWBP_KeyBindWidget::HandleSelectingChanged()
{
	UpdateIcon(GetCurrentKey());
}

void UWBP_KeyBindWidget::HandleSettingsChanged(UEnhancedInputUserSettings* Settings)
{
	// Another box may have swapped keys with this one
	if (KeySelector && !KeySelector->GetIsSelectingKey())
	{
		RefreshDisplay();
	}
}

void UWBP_KeyBindWidget::HandleKeySelected(FInputChord SelectedChord)
{
	if (bRefreshing)
	{
		return;
	}

	UEnhancedInputUserSettings* Settings = GetInputSettings();
	const FKey NewKey = SelectedChord.Key;
	const FKey OldKey = GetCurrentKey();

	if (!Settings || MappingName.IsNone() || !NewKey.IsValid() || NewKey == OldKey)
	{
		RefreshDisplay();
		return;
	}

	// Find anything else already using the new key
	TArray<FMapPlayerKeyArgs> Swaps;
	if (const UEnhancedPlayerMappableKeyProfile* Profile = Settings->GetActiveKeyProfile())
	{
		for (const auto& Row : Profile->GetPlayerMappingRows())
		{
			for (const FPlayerKeyMapping& Mapping : Row.Value.Mappings)
			{
				if (Mapping.GetMappingName() != MappingName && Mapping.GetCurrentKey() == NewKey)
				{
					FMapPlayerKeyArgs Args;
					Args.MappingName = Mapping.GetMappingName();
					Args.Slot = Mapping.GetSlot();
					Args.NewKey = OldKey;
					Swaps.Add(Args);
				}
			}
		}
	}

	FMapPlayerKeyArgs NewArgs;
	NewArgs.MappingName = MappingName;
	NewArgs.Slot = EPlayerMappableKeySlot::First;
	NewArgs.NewKey = NewKey;
	Swaps.Add(NewArgs);

	for (const FMapPlayerKeyArgs& Args : Swaps)
	{
		FGameplayTagContainer FailureReason;
		Settings->MapPlayerKey(Args, FailureReason);

		if (!FailureReason.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("KeyBind: Could not map %s: %s"), *Args.MappingName.ToString(), *FailureReason.ToString());
		}
	}

	Settings->ApplySettings();
	Settings->AsyncSaveSettings();
	RefreshDisplay();
}