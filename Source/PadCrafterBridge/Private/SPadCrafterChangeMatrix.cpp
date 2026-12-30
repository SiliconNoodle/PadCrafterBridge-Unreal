#include "SPadCrafterChangeMatrix.h"

#include "InputAction.h"
#include "PadCrafterSync.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PadCrafterMatrix"

void SPadCrafterChangeMatrix::Construct(const FArguments& InArgs, FPadCrafterImport* InImport,
	TSharedRef<SWindow> InWindow)
{
	Import = InImport;
	Window = InWindow;

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8)
		[ BuildActionPickers() ]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(8)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[ SAssignNew(MatrixHolder, SVerticalBox) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8)
		[
			SNew(SBox)
			.MaxDesiredHeight(110)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SNew(STextBlock)
					.AutoWrapText(true)
					.Text(FText::FromString(FString::Join(Import->Warnings, TEXT("\n"))))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
			[
				SNew(SButton).Text(LOCTEXT("Apply", "Apply"))
				.OnClicked_Lambda([this]()
				{
					bAccepted = true;
					if (const TSharedPtr<SWindow> Pinned = Window.Pin()) { Pinned->RequestDestroyWindow(); }
					return FReply::Handled();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(LOCTEXT("Cancel", "Cancel"))
				.OnClicked_Lambda([this]()
				{
					if (const TSharedPtr<SWindow> Pinned = Window.Pin()) { Pinned->RequestDestroyWindow(); }
					return FReply::Handled();
				})
			]
		]
	];

	Refresh();
}

void SPadCrafterChangeMatrix::Refresh()
{
	// A picker can report its first selection while the window is still being built.
	if (!MatrixHolder.IsValid())
	{
		return;
	}

	auto ChoiceKey = [](const FPadCrafterKeyChange& Change)
	{
		return FString::Printf(TEXT("%d|%s"), Change.Context, *Change.Input);
	};

	for (const FPadCrafterKeyChange& Change : Import->Changes)
	{
		Choices.Add(ChoiceKey(Change), Change.bUseUrl);
	}
	Import->ComputeChanges();
	for (FPadCrafterKeyChange& Change : Import->Changes)
	{
		if (const bool* Chosen = Choices.Find(ChoiceKey(Change)))
		{
			Change.bUseUrl = *Chosen;
		}
	}

	MatrixHolder->ClearChildren();
	MatrixHolder->AddSlot().AutoHeight()[ BuildMatrix() ];
}

TSharedRef<SWidget> SPadCrafterChangeMatrix::BuildMatrix()
{
	using namespace PadCrafterSync;

	// Rows are ordered by mapping context, then input name.
	auto InputText = [](const FString& Input)
	{
		return FromUtf8(PadCrafterCore::DisplayInput(ToUtf8(Input)));
	};
	TArray<int32> Rows;
	for (int32 Index = 0; Index < Import->Changes.Num(); ++Index)
	{
		if (Import->Changes[Index].Decision != PadCrafterCore::EDecision::NoChange)
		{
			Rows.Add(Index);
		}
	}
	Rows.Sort([this, &InputText](int32 A, int32 B)
	{
		const FPadCrafterKeyChange& Left = Import->Changes[A];
		const FPadCrafterKeyChange& Right = Import->Changes[B];
		return Left.Context != Right.Context ? Left.Context < Right.Context
			: InputText(Left.Input) < InputText(Right.Input);
	});

	if (Rows.Num() == 0)
	{
		return SNew(STextBlock).Text(LOCTEXT("None", "There are no mapping changes."));
	}

	TSharedRef<SGridPanel> Grid = SNew(SGridPanel)
		.FillColumn(0, 1.f).FillColumn(2, 1.f).FillColumn(4, 1.f);

	auto AddText = [&Grid](int32 Column, int32 Row, const FText& Text)
	{
		Grid->AddSlot(Column, Row).Padding(6, 3).VAlign(VAlign_Center)
		[ SNew(STextBlock).Text(Text) ];
	};

	AddText(0, 0, LOCTEXT("Context", "Mapping Context"));
	AddText(1, 0, LOCTEXT("Input", "Input"));
	AddText(2, 0, LOCTEXT("UnrealAction", "Unreal Action"));
	AddText(3, 0, LOCTEXT("KeepUnreal", "Keep Unreal"));
	AddText(4, 0, LOCTEXT("UrlAction", "URL Action"));
	AddText(5, 0, LOCTEXT("KeepUrl", "Keep URL"));

	int32 Row = 1;
	for (const int32 Index : Rows)
	{
		const FPadCrafterKeyChange& Change = Import->Changes[Index];

		auto Radio = [this, Index](bool bUrlSide)
		{
			return SNew(SCheckBox)
				.Style(FAppStyle::Get(), "RadioButton")
				.IsChecked_Lambda([this, Index, bUrlSide]()
				{
					return Import->Changes.IsValidIndex(Index) && Import->Changes[Index].bUseUrl == bUrlSide
						? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
				})
				// Clicking either button selects its side, which clears the other.
				.OnCheckStateChanged_Lambda([this, Index, bUrlSide](ECheckBoxState)
				{
					if (Import->Changes.IsValidIndex(Index))
					{
						Import->Changes[Index].bUseUrl = bUrlSide;
					}
				});
		};

		AddText(0, Row, FText::FromString(Import->Contexts[Change.Context].Tab));
		AddText(1, Row, FText::FromString(InputText(Change.Input)));
		AddText(2, Row, FText::FromString(ActionNames(Change.Current)));
		Grid->AddSlot(3, Row).Padding(6, 3).HAlign(HAlign_Center)[ Radio(false) ];
		AddText(4, Row, FText::FromString(Change.UrlText));
		Grid->AddSlot(5, Row).Padding(6, 3).HAlign(HAlign_Center)[ Radio(true) ];
		++Row;
	}
	return Grid;
}

TSharedRef<SWidget> SPadCrafterChangeMatrix::BuildActionPickers()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

	for (int32 ActionIndex = 0; ActionIndex < Import->Actions.Num(); ++ActionIndex)
	{
		const FPadCrafterActionPlan& Action = Import->Actions[ActionIndex];
		if (!Action.IsAmbiguous())
		{
			continue;
		}

		TSharedPtr<TArray<TSharedPtr<FString>>> Options = MakeShared<TArray<TSharedPtr<FString>>>();
		TSharedPtr<FString> Selected;
		for (const FAssetData& Candidate : Action.Candidates)
		{
			Options->Add(MakeShared<FString>(Candidate.GetObjectPathString()));
			if (Candidate.GetObjectPathString() == Action.Path())
			{
				Selected = Options->Last();
			}
		}
		PickerOptions.Add(Options);

		Box->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
			[
				SNew(STextBlock).Text(FText::Format(LOCTEXT("Several", "Several actions match \"{0}\":"),
					FText::FromString(Action.Label)))
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SComboBox<TSharedPtr<FString>>)
				.OptionsSource(Options.Get())
				.InitiallySelectedItem(Selected)
				.OnGenerateWidget_Lambda([](TSharedPtr<FString> Item) -> TSharedRef<SWidget>
				{
					return SNew(STextBlock).Text(FText::FromString(*Item));
				})
				.OnSelectionChanged_Lambda([this, ActionIndex](TSharedPtr<FString> Item, ESelectInfo::Type)
				{
					if (!Item.IsValid())
					{
						return;
					}
					FPadCrafterActionPlan& Target = Import->Actions[ActionIndex];
					for (const FAssetData& Candidate : Target.Candidates)
					{
						if (Candidate.GetObjectPathString() == *Item)
						{
							Target.Existing = Cast<UInputAction>(Candidate.GetAsset());
						}
					}
					Refresh();
				})
				[
					SNew(STextBlock).Text_Lambda([this, ActionIndex]()
					{
						return FText::FromString(Import->Actions[ActionIndex].Path());
					})
				]
			]
		];
	}
	return Box;
}

#undef LOCTEXT_NAMESPACE
