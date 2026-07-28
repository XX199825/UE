#include "SequenceSpawnableToolsModule.h"

#include "Framework/Application/SlateApplication.h"
#include "LevelSequence.h"
#include "LevelSequenceEditorBlueprintLibrary.h"
#include "MovieScene.h"
#include "MovieSceneBindingProxy.h"
#include "ToolMenus.h"
#include "Widgets/Input/SButton.h"
#include "GameFramework/Actor.h"
#include "MovieScenePossessable.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "FSequenceSpawnableToolsModule"

namespace SequenceSpawnableTools
{
struct FBindingRow
{
    FMovieSceneBindingProxy Binding;
    FString DisplayName;
    FString ActorClassName;
    bool bSelected = true;
};

class SSequenceSpawnableConverter : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SSequenceSpawnableConverter) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs)
    {
        RefreshRows();

        ChildSlot
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(8.0f)
            [
                SNew(STextBlock)
                .Text(this, &SSequenceSpawnableConverter::GetHeaderText)
            ]
            + SVerticalBox::Slot()
            .FillHeight(1.0f)
            .Padding(8.0f, 0.0f)
            [
                SNew(SBorder)
                [
                    SAssignNew(ListView, SListView<TSharedPtr<FBindingRow>>)
                    .ListItemsSource(&Rows)
                    .OnGenerateRow(this, &SSequenceSpawnableConverter::GenerateRow)
                ]
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(8.0f)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot()
                .AutoWidth()
                [
                    SNew(SButton)
                    .Text(LOCTEXT("Refresh", "Refresh"))
                    .OnClicked(this, &SSequenceSpawnableConverter::OnRefreshClicked)
                ]
                + SHorizontalBox::Slot()
                .AutoWidth()
                .Padding(8.0f, 0.0f)
                [
                    SNew(SButton)
                    .Text(LOCTEXT("ConvertSelected", "Convert Selected To Spawnable"))
                    .OnClicked(this, &SSequenceSpawnableConverter::OnConvertClicked)
                    .IsEnabled(this, &SSequenceSpawnableConverter::HasSelectedRows)
                ]
            ]
        ];
    }

private:
    void RefreshRows()
    {
        Rows.Reset();
        ULevelSequence* Sequence = ULevelSequenceEditorBlueprintLibrary::GetCurrentLevelSequence();
        if (!Sequence || !Sequence->GetMovieScene())
        {
            return;
        }

        UMovieScene* MovieScene = Sequence->GetMovieScene();
        for (const FMovieScenePossessable& Possessable : MovieScene->GetPossessables())
        {
            const FGuid BindingGuid = Possessable.GetGuid();
            const TArray<UObject*> BoundObjects = ULevelSequenceEditorBlueprintLibrary::GetBoundObjects(FMovieSceneBindingProxy(BindingGuid, Sequence));
            for (UObject* BoundObject : BoundObjects)
            {
                AActor* Actor = Cast<AActor>(BoundObject);
                if (!Actor)
                {
                    continue;
                }

                TSharedPtr<FBindingRow> Row = MakeShared<FBindingRow>();
                Row->Binding = FMovieSceneBindingProxy(BindingGuid, Sequence);
                Row->DisplayName = Possessable.GetName();
                Row->ActorClassName = Actor->GetClass()->GetName();
                Rows.Add(Row);
                break;
            }
        }

        Rows.Sort([](const TSharedPtr<FBindingRow>& Left, const TSharedPtr<FBindingRow>& Right)
        {
            const int32 ClassCompare = Left->ActorClassName.Compare(Right->ActorClassName);
            return ClassCompare == 0 ? Left->DisplayName < Right->DisplayName : ClassCompare < 0;
        });

        if (ListView.IsValid())
        {
            ListView->RequestListRefresh();
        }
    }

    TSharedRef<ITableRow> GenerateRow(TSharedPtr<FBindingRow> Row, const TSharedRef<STableViewBase>& OwnerTable)
    {
        return SNew(STableRow<TSharedPtr<FBindingRow>>, OwnerTable)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(SCheckBox)
                .IsChecked_Lambda([Row]() { return Row->bSelected ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                .OnCheckStateChanged_Lambda([Row](ECheckBoxState NewState) { Row->bSelected = NewState == ECheckBoxState::Checked; })
            ]
            + SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(STextBlock).Text(FText::FromString(Row->DisplayName))
            ]
            + SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(STextBlock).Text(FText::FromString(Row->ActorClassName))
            ]
        ];
    }

    FText GetHeaderText() const
    {
        ULevelSequence* Sequence = ULevelSequenceEditorBlueprintLibrary::GetCurrentLevelSequence();
        if (!Sequence)
        {
            return LOCTEXT("NoSequence", "No open Level Sequence found. Open a sequence in Sequencer, then click Refresh.");
        }
        return FText::Format(LOCTEXT("Header", "Current Sequence: {0} — possessable actor bindings grouped by Actor class"), FText::FromString(Sequence->GetName()));
    }

    bool HasSelectedRows() const
    {
        return Rows.ContainsByPredicate([](const TSharedPtr<FBindingRow>& Row) { return Row->bSelected; });
    }

    FReply OnRefreshClicked()
    {
        RefreshRows();
        return FReply::Handled();
    }

    FReply OnConvertClicked()
    {
        for (const TSharedPtr<FBindingRow>& Row : Rows)
        {
            if (Row->bSelected)
            {
                ULevelSequenceEditorBlueprintLibrary::ConvertToSpawnable(Row->Binding);
            }
        }
        RefreshRows();
        return FReply::Handled();
    }

    TArray<TSharedPtr<FBindingRow>> Rows;
    TSharedPtr<SListView<TSharedPtr<FBindingRow>>> ListView;
};
}

void FSequenceSpawnableToolsModule::StartupModule()
{
    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FSequenceSpawnableToolsModule::RegisterMenus));
}

void FSequenceSpawnableToolsModule::ShutdownModule()
{
    UToolMenus::UnRegisterStartupCallback(this);
    UToolMenus::UnregisterOwner(this);
}

void FSequenceSpawnableToolsModule::RegisterMenus()
{
    FToolMenuOwnerScoped OwnerScoped(this);
    UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
    FToolMenuSection& Section = Menu->FindOrAddSection("Sequencer");
    Section.AddMenuEntry(
        "SequenceSpawnableConverter",
        LOCTEXT("MenuLabel", "Sequence Spawnable Converter"),
        LOCTEXT("MenuTooltip", "Select possessable actors from the current Level Sequence and convert them to spawnables."),
        FSlateIcon(),
        FUIAction(FExecuteAction::CreateRaw(this, &FSequenceSpawnableToolsModule::OpenConverterWindow)));
}

void FSequenceSpawnableToolsModule::OpenConverterWindow()
{
    TSharedRef<SWindow> Window = SNew(SWindow)
        .Title(LOCTEXT("WindowTitle", "Sequence Spawnable Converter"))
        .ClientSize(FVector2D(720.0f, 480.0f))
        .SupportsMaximize(false)
        .SupportsMinimize(false)
        [
            SNew(SequenceSpawnableTools::SSequenceSpawnableConverter)
        ];

    FSlateApplication::Get().AddWindow(Window);
}

IMPLEMENT_MODULE(FSequenceSpawnableToolsModule, SequenceSpawnableTools)

#undef LOCTEXT_NAMESPACE
