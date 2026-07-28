#include "SequenceSpawnableToolsModule.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/UIAction.h"
#include "GameFramework/Actor.h"
#include "LevelSequence.h"
#include "LevelSequenceEditorBlueprintLibrary.h"
#include "Misc/MessageDialog.h"
#include "MovieScene.h"
#include "MovieSceneBindingProxy.h"
#include "MovieScenePossessable.h"
#include "MovieSceneSequence.h"
#include "MovieSceneSpawnable.h"
#include "Sections/MovieSceneSubSection.h"
#include "ScopedTransaction.h"
#include "ToolMenus.h"
#include "Tracks/MovieSceneSubTrack.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Views/STreeView.h"

#define LOCTEXT_NAMESPACE "FSequenceSpawnableToolsModule"

namespace SequenceSpawnableTools
{
enum class EBindingStatus : uint8
{
    Possessable,
    Spawnable
};

struct FBindingEntry
{
    FMovieSceneBindingProxy Binding;
    TWeakObjectPtr<ULevelSequence> Sequence;
    FString BindingName;
    FString ActorClassName;
    FString SequencePath;
    EBindingStatus Status = EBindingStatus::Possessable;
    bool bSelected = true;
};

struct FTreeNode
{
    bool bIsGroup = false;
    FString GroupName;
    TSharedPtr<FBindingEntry> Entry;
    TArray<TSharedPtr<FTreeNode>> Children;

    static TSharedRef<FTreeNode> MakeGroup(const FString& InGroupName)
    {
        TSharedRef<FTreeNode> Node = MakeShared<FTreeNode>();
        Node->bIsGroup = true;
        Node->GroupName = InGroupName;
        return Node;
    }

    static TSharedRef<FTreeNode> MakeEntry(const TSharedPtr<FBindingEntry>& InEntry)
    {
        TSharedRef<FTreeNode> Node = MakeShared<FTreeNode>();
        Node->Entry = InEntry;
        return Node;
    }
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
            .AutoHeight()
            .Padding(8.0f, 0.0f, 8.0f, 6.0f)
            [
                SNew(SSearchBox)
                .HintText(LOCTEXT("SearchHint", "Search actor name or Actor Class..."))
                .OnTextChanged(this, &SSequenceSpawnableConverter::OnSearchTextChanged)
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(8.0f, 0.0f, 8.0f, 6.0f)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 16.0f, 0.0f)
                [
                    SNew(SCheckBox)
                    .IsChecked(this, &SSequenceSpawnableConverter::GetOnlySequencerSelectedState)
                    .OnCheckStateChanged(this, &SSequenceSpawnableConverter::OnOnlySequencerSelectedChanged)
                    [
                        SNew(STextBlock).Text(LOCTEXT("OnlySelected", "Only current Sequencer selection"))
                    ]
                ]
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SCheckBox)
                    .IsChecked(this, &SSequenceSpawnableConverter::GetIncludeSubSequencesState)
                    .OnCheckStateChanged(this, &SSequenceSpawnableConverter::OnIncludeSubSequencesChanged)
                    [
                        SNew(STextBlock).Text(LOCTEXT("RecursiveSubSequences", "Include subsequences recursively"))
                    ]
                ]
            ]
            + SVerticalBox::Slot()
            .FillHeight(1.0f)
            .Padding(8.0f, 0.0f)
            [
                SNew(SBorder)
                [
                    SAssignNew(TreeView, STreeView<TSharedPtr<FTreeNode>>)
                    .TreeItemsSource(&RootNodes)
                    .OnGenerateRow(this, &SSequenceSpawnableConverter::GenerateTreeRow)
                    .OnGetChildren(this, &SSequenceSpawnableConverter::GetChildren)
                ]
            ]
            + SVerticalBox::Slot()
            .AutoHeight()
            .Padding(8.0f)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth()
                [
                    SNew(SButton)
                    .Text(LOCTEXT("Refresh", "Refresh"))
                    .OnClicked(this, &SSequenceSpawnableConverter::OnRefreshClicked)
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f)
                [
                    SNew(SButton)
                    .Text(LOCTEXT("SelectAllVisible", "Select All Visible"))
                    .OnClicked_Lambda([this]() { SetVisibleRowsSelected(true); return FReply::Handled(); })
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f)
                [
                    SNew(SButton)
                    .Text(LOCTEXT("SelectNoneVisible", "Select None Visible"))
                    .OnClicked_Lambda([this]() { SetVisibleRowsSelected(false); return FReply::Handled(); })
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f)
                [
                    SNew(SButton)
                    .Text(LOCTEXT("ConvertSelectedToSpawnable", "Convert Selected To Spawnable"))
                    .OnClicked(this, &SSequenceSpawnableConverter::OnConvertToSpawnableClicked)
                    .IsEnabled(this, &SSequenceSpawnableConverter::HasSelectedPossessables)
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(8.0f, 0.0f)
                [
                    SNew(SButton)
                    .Text(LOCTEXT("ConvertSelectedToPossessable", "Convert Selected To Possessable"))
                    .OnClicked(this, &SSequenceSpawnableConverter::OnConvertToPossessableClicked)
                    .IsEnabled(this, &SSequenceSpawnableConverter::HasSelectedSpawnables)
                ]
            ]
        ];
    }

private:
    void RefreshRows()
    {
        AllEntries.Reset();
        RootNodes.Reset();

        ULevelSequence* Sequence = ULevelSequenceEditorBlueprintLibrary::GetCurrentLevelSequence();
        if (Sequence)
        {
            TSet<FGuid> SelectedRootBindings;
            if (bOnlySequencerSelected)
            {
                for (const FMovieSceneBindingProxy& SelectedBinding : ULevelSequenceEditorBlueprintLibrary::GetSelectedBindings())
                {
                    SelectedRootBindings.Add(SelectedBinding.BindingID);
                }
            }
            CollectSequence(Sequence, Sequence->GetName(), SelectedRootBindings, true);
        }

        RebuildTree();
    }

    void CollectSequence(ULevelSequence* Sequence, const FString& SequencePath, const TSet<FGuid>& SelectedRootBindings, const bool bIsRootSequence)
    {
        if (!Sequence || !Sequence->GetMovieScene())
        {
            return;
        }

        UMovieScene* MovieScene = Sequence->GetMovieScene();
        for (const FMovieScenePossessable& Possessable : MovieScene->GetPossessables())
        {
            if (bOnlySequencerSelected && bIsRootSequence && !SelectedRootBindings.Contains(Possessable.GetGuid()))
            {
                continue;
            }

            UClass* PossessedClass = Possessable.GetPossessedObjectClass();
            if (!PossessedClass || !PossessedClass->IsChildOf(AActor::StaticClass()))
            {
                continue;
            }

            TSharedPtr<FBindingEntry> Entry = MakeShared<FBindingEntry>();
            Entry->Binding = FMovieSceneBindingProxy(Possessable.GetGuid(), Sequence);
            Entry->Sequence = Sequence;
            Entry->BindingName = Possessable.GetName();
            Entry->ActorClassName = PossessedClass->GetName();
            Entry->SequencePath = SequencePath;
            Entry->Status = EBindingStatus::Possessable;
            AllEntries.Add(Entry);
        }

        for (int32 Index = 0; Index < MovieScene->GetSpawnableCount(); ++Index)
        {
            const FMovieSceneSpawnable& Spawnable = MovieScene->GetSpawnable(Index);
            UObject* ObjectTemplate = Spawnable.GetObjectTemplate();
            if (!ObjectTemplate || !ObjectTemplate->GetClass()->IsChildOf(AActor::StaticClass()))
            {
                continue;
            }

            TSharedPtr<FBindingEntry> Entry = MakeShared<FBindingEntry>();
            Entry->Binding = FMovieSceneBindingProxy(Spawnable.GetGuid(), Sequence);
            Entry->Sequence = Sequence;
            Entry->BindingName = Spawnable.GetName();
            Entry->ActorClassName = ObjectTemplate->GetClass()->GetName();
            Entry->SequencePath = SequencePath;
            Entry->Status = EBindingStatus::Spawnable;
            Entry->bSelected = false;
            AllEntries.Add(Entry);
        }

        if (!bIncludeSubSequences)
        {
            return;
        }

        for (UMovieSceneTrack* Track : MovieScene->GetTracks())
        {
            UMovieSceneSubTrack* SubTrack = Cast<UMovieSceneSubTrack>(Track);
            if (!SubTrack)
            {
                continue;
            }

            for (UMovieSceneSection* Section : SubTrack->GetAllSections())
            {
                UMovieSceneSubSection* SubSection = Cast<UMovieSceneSubSection>(Section);
                ULevelSequence* SubSequence = SubSection ? Cast<ULevelSequence>(SubSection->GetSequence()) : nullptr;
                if (SubSequence)
                {
                    CollectSequence(SubSequence, FString::Printf(TEXT("%s / %s"), *SequencePath, *SubSequence->GetName()), SelectedRootBindings, false);
                }
            }
        }
    }

    void RebuildTree()
    {
        RootNodes.Reset();
        TMap<FString, TSharedPtr<FTreeNode>> GroupNodes;

        for (const TSharedPtr<FBindingEntry>& Entry : AllEntries)
        {
            if (!MatchesSearch(Entry))
            {
                continue;
            }

            TSharedPtr<FTreeNode>& GroupNode = GroupNodes.FindOrAdd(Entry->ActorClassName);
            if (!GroupNode.IsValid())
            {
                GroupNode = FTreeNode::MakeGroup(Entry->ActorClassName);
                RootNodes.Add(GroupNode);
            }
            GroupNode->Children.Add(FTreeNode::MakeEntry(Entry));
        }

        RootNodes.Sort([](const TSharedPtr<FTreeNode>& Left, const TSharedPtr<FTreeNode>& Right)
        {
            return Left->GroupName < Right->GroupName;
        });

        for (const TSharedPtr<FTreeNode>& Group : RootNodes)
        {
            Group->Children.Sort([](const TSharedPtr<FTreeNode>& Left, const TSharedPtr<FTreeNode>& Right)
            {
                return Left->Entry->BindingName < Right->Entry->BindingName;
            });
        }

        if (TreeView.IsValid())
        {
            TreeView->RequestTreeRefresh();
            for (const TSharedPtr<FTreeNode>& Group : RootNodes)
            {
                TreeView->SetItemExpansion(Group, true);
            }
        }
    }

    bool MatchesSearch(const TSharedPtr<FBindingEntry>& Entry) const
    {
        if (SearchText.IsEmpty())
        {
            return true;
        }

        const FString Search = SearchText.ToString();
        return Entry->BindingName.Contains(Search, ESearchCase::IgnoreCase) || Entry->ActorClassName.Contains(Search, ESearchCase::IgnoreCase) || Entry->SequencePath.Contains(Search, ESearchCase::IgnoreCase);
    }

    TSharedRef<ITableRow> GenerateTreeRow(TSharedPtr<FTreeNode> Node, const TSharedRef<STableViewBase>& OwnerTable)
    {
        if (Node->bIsGroup)
        {
            return SNew(STableRow<TSharedPtr<FTreeNode>>, OwnerTable)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(4.0f)
                [
                    SNew(STextBlock)
                    .Text(FText::Format(LOCTEXT("GroupLabel", "{0} ({1})"), FText::FromString(Node->GroupName), Node->Children.Num()))
                    .ColorAndOpacity(FSlateColor(FLinearColor(0.45f, 0.7f, 1.0f)))
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f)
                [
                    SNew(SButton)
                    .Text(LOCTEXT("GroupSelectAll", "All"))
                    .OnClicked_Lambda([this, Node]() { SetGroupSelected(Node, true); return FReply::Handled(); })
                ]
                + SHorizontalBox::Slot().AutoWidth().Padding(4.0f, 0.0f)
                [
                    SNew(SButton)
                    .Text(LOCTEXT("GroupSelectNone", "None"))
                    .OnClicked_Lambda([this, Node]() { SetGroupSelected(Node, false); return FReply::Handled(); })
                ]
            ];
        }

        const TSharedPtr<FBindingEntry> Entry = Node->Entry;
        return SNew(STableRow<TSharedPtr<FTreeNode>>, OwnerTable)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(SCheckBox)
                .IsChecked_Lambda([Entry]() { return Entry->bSelected ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
                .OnCheckStateChanged_Lambda([Entry](ECheckBoxState NewState) { Entry->bSelected = NewState == ECheckBoxState::Checked; })
            ]
            + SHorizontalBox::Slot().FillWidth(0.28f).VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(STextBlock).Text(FText::FromString(Entry->BindingName))
            ]
            + SHorizontalBox::Slot().FillWidth(0.22f).VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(STextBlock)
                .Text(FText::FromString(GetStatusText(Entry->Status)))
                .ColorAndOpacity(GetStatusColor(Entry->Status))
            ]
            + SHorizontalBox::Slot().FillWidth(0.25f).VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(STextBlock).Text(FText::FromString(Entry->ActorClassName))
            ]
            + SHorizontalBox::Slot().FillWidth(0.25f).VAlign(VAlign_Center).Padding(4.0f)
            [
                SNew(STextBlock).Text(FText::FromString(Entry->SequencePath))
            ]
        ];
    }

    void GetChildren(TSharedPtr<FTreeNode> Node, TArray<TSharedPtr<FTreeNode>>& OutChildren) const
    {
        OutChildren = Node->Children;
    }

    FText GetHeaderText() const
    {
        ULevelSequence* Sequence = ULevelSequenceEditorBlueprintLibrary::GetCurrentLevelSequence();
        if (!Sequence)
        {
            return LOCTEXT("NoSequence", "No open Level Sequence found. Open a sequence in Sequencer, then click Refresh.");
        }

        const int32 PossessableCount = AllEntries.FilterByPredicate([](const TSharedPtr<FBindingEntry>& Entry)
        {
            return Entry->Status == EBindingStatus::Possessable;
        }).Num();
        const int32 SpawnableCount = AllEntries.Num() - PossessableCount;

        return FText::Format(
            LOCTEXT("Header", "Current Sequence: {0} — {1} possessable, {2} spawnable actor bindings shown by Actor Class"),
            FText::FromString(Sequence->GetName()),
            PossessableCount,
            SpawnableCount);
    }

    static FString GetStatusText(const EBindingStatus Status)
    {
        return Status == EBindingStatus::Possessable ? TEXT("Possessable") : TEXT("Spawnable");
    }

    static FSlateColor GetStatusColor(const EBindingStatus Status)
    {
        return Status == EBindingStatus::Possessable
            ? FSlateColor(FLinearColor(1.0f, 0.72f, 0.18f))
            : FSlateColor(FLinearColor(0.25f, 0.9f, 0.35f));
    }

    bool HasSelectedPossessables() const
    {
        return AllEntries.ContainsByPredicate([](const TSharedPtr<FBindingEntry>& Entry)
        {
            return Entry->bSelected && Entry->Status == EBindingStatus::Possessable;
        });
    }

    bool HasSelectedSpawnables() const
    {
        return AllEntries.ContainsByPredicate([](const TSharedPtr<FBindingEntry>& Entry)
        {
            return Entry->bSelected && Entry->Status == EBindingStatus::Spawnable;
        });
    }

    FReply OnRefreshClicked()
    {
        RefreshRows();
        return FReply::Handled();
    }

    void OnSearchTextChanged(const FText& InSearchText)
    {
        SearchText = InSearchText;
        RebuildTree();
    }

    ECheckBoxState GetOnlySequencerSelectedState() const
    {
        return bOnlySequencerSelected ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
    }

    void OnOnlySequencerSelectedChanged(ECheckBoxState NewState)
    {
        bOnlySequencerSelected = NewState == ECheckBoxState::Checked;
        RefreshRows();
    }

    ECheckBoxState GetIncludeSubSequencesState() const
    {
        return bIncludeSubSequences ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
    }

    void OnIncludeSubSequencesChanged(ECheckBoxState NewState)
    {
        bIncludeSubSequences = NewState == ECheckBoxState::Checked;
        RefreshRows();
    }

    void SetGroupSelected(const TSharedPtr<FTreeNode>& GroupNode, const bool bInSelected)
    {
        for (const TSharedPtr<FTreeNode>& Child : GroupNode->Children)
        {
            Child->Entry->bSelected = bInSelected;
        }
        RefreshTreeOnly();
    }

    void SetVisibleRowsSelected(const bool bInSelected)
    {
        for (const TSharedPtr<FTreeNode>& Group : RootNodes)
        {
            SetGroupSelected(Group, bInSelected);
        }
        RefreshTreeOnly();
    }

    void RefreshTreeOnly()
    {
        if (TreeView.IsValid())
        {
            TreeView->RequestTreeRefresh();
        }
    }

    FReply OnConvertToSpawnableClicked()
    {
        return ConvertSelectedBindings(
            EBindingStatus::Possessable,
            LOCTEXT("ConfirmConvertToSpawnable", "Convert {0} selected possessable actor binding(s) to spawnables?\n\nThis modifies the Level Sequence asset(s)."),
            LOCTEXT("ConvertToSpawnableTransaction", "Convert Sequence Bindings To Spawnables"),
            LOCTEXT("ConvertToSpawnableComplete", "Converted {0} actor binding(s) to spawnables."));
    }

    FReply OnConvertToPossessableClicked()
    {
        return ConvertSelectedBindings(
            EBindingStatus::Spawnable,
            LOCTEXT("ConfirmConvertToPossessable", "Convert {0} selected spawnable actor binding(s) to possessables?\n\nThis modifies the Level Sequence asset(s) and creates/binds level actors as needed."),
            LOCTEXT("ConvertToPossessableTransaction", "Convert Sequence Bindings To Possessables"),
            LOCTEXT("ConvertToPossessableComplete", "Converted {0} actor binding(s) to possessables."));
    }

    FReply ConvertSelectedBindings(const EBindingStatus SourceStatus, const FText ConfirmFormat, const FText TransactionText, const FText CompleteFormat)
    {
        TArray<TSharedPtr<FBindingEntry>> EntriesToConvert;
        for (const TSharedPtr<FBindingEntry>& Entry : AllEntries)
        {
            if (Entry->bSelected && Entry->Status == SourceStatus && MatchesSearch(Entry))
            {
                EntriesToConvert.Add(Entry);
            }
        }

        if (EntriesToConvert.IsEmpty())
        {
            return FReply::Handled();
        }

        const EAppReturnType::Type Confirmation = FMessageDialog::Open(
            EAppMsgType::YesNo,
            FText::Format(ConfirmFormat, EntriesToConvert.Num()));

        if (Confirmation != EAppReturnType::Yes)
        {
            return FReply::Handled();
        }

        int32 ConvertedCount = 0;
        const FScopedTransaction Transaction(TransactionText);
        for (const TSharedPtr<FBindingEntry>& Entry : EntriesToConvert)
        {
            if (Entry->Sequence.IsValid())
            {
                Entry->Sequence->Modify();
                if (SourceStatus == EBindingStatus::Possessable)
                {
                    ULevelSequenceEditorBlueprintLibrary::ConvertToSpawnable(Entry->Binding);
                }
                else
                {
                    ULevelSequenceEditorBlueprintLibrary::ConvertToPossessable(Entry->Binding);
                }
                ++ConvertedCount;
            }
        }

        RefreshRows();

        FMessageDialog::Open(
            EAppMsgType::Ok,
            FText::Format(CompleteFormat, ConvertedCount));

        return FReply::Handled();
    }

    TArray<TSharedPtr<FBindingEntry>> AllEntries;
    TArray<TSharedPtr<FTreeNode>> RootNodes;
    TSharedPtr<STreeView<TSharedPtr<FTreeNode>>> TreeView;
    FText SearchText;
    bool bOnlySequencerSelected = false;
    bool bIncludeSubSequences = false;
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
        .ClientSize(FVector2D(980.0f, 640.0f))
        .SupportsMaximize(false)
        .SupportsMinimize(false)
        [
            SNew(SequenceSpawnableTools::SSequenceSpawnableConverter)
        ];

    FSlateApplication::Get().AddWindow(Window);
}

IMPLEMENT_MODULE(FSequenceSpawnableToolsModule, SequenceSpawnableTools)

#undef LOCTEXT_NAMESPACE
