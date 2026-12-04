#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Framework/Commands/InputChord.h"
#include "WBP_KeyBindWidget.generated.h"

class UInputKeySelector;
class UImage;
class UInputMappingContext;
class UKeyIconSet;
class UEnhancedInputUserSettings;

// A single remappable key box
UCLASS()
class RAVENWATCH_API UWBP_KeyBindWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UInputKeySelector> KeySelector;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> KeyIcon;

	// Must match the Name in the mapping's Player Mappable Key Settings
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Key Binding")
	FName MappingName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Key Binding")
	TObjectPtr<UInputMappingContext> MappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Key Binding")
	TObjectPtr<UKeyIconSet> IconSet;

private:
	UEnhancedInputUserSettings* GetInputSettings() const;
	FKey GetCurrentKey() const;
	void RefreshDisplay();
	void UpdateIcon(const FKey& Key);

	UFUNCTION()
	void HandleKeySelected(FInputChord SelectedChord);

	UFUNCTION()
	void HandleSelectingChanged();

	UFUNCTION()
	void HandleSettingsChanged(UEnhancedInputUserSettings* Settings);

	// Stops SetSelectedKey from being treated as a player rebind
	bool bRefreshing = false;
};