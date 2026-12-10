#pragma once

#include <SlateIMWidgetBase.h>
#include <Toolkits/BaseToolkit.h>

class SBox;
class SEditableTextBox;
class UEdMode;
class US7LevelAuthoringMode;
class AS7LevelAuthoringDocument;

class FS7LevelAuthoringModeToolkit final
    : public FModeToolkit
    , private FSlateIMExposedBase {
  public:
    FS7LevelAuthoringModeToolkit();
    void Init(TSharedPtr<IToolkitHost> const& toolkit_host,
              TWeakObjectPtr<UEdMode> owning_mode) override;
    auto GetToolkitFName() const -> FName override;
    auto GetBaseToolkitName() const -> FText override;
    auto GetInlineContent() const -> TSharedPtr<SWidget> override;
  private:
    void DrawContent(float delta_time) override;
    void commit_script_id(FText const& text, ETextCommit::Type commit);

    TWeakObjectPtr<US7LevelAuthoringMode> mode_;
    TWeakObjectPtr<AS7LevelAuthoringDocument> displayed_document_;
    FString displayed_id_;
    TSharedPtr<SEditableTextBox> entity_id_;
    TSharedPtr<SBox> content_;
};
