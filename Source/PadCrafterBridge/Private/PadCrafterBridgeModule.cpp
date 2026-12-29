#include "Framework/Application/SlateApplication.h"
#include "Modules/ModuleManager.h"
#include "SPadCrafterImportDialog.h"
#include "ToolMenus.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "PadCrafterBridge"

class FPadCrafterBridgeModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UToolMenus::RegisterStartupCallback(
			FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FPadCrafterBridgeModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}

private:
	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(this);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
		FToolMenuSection& Section = Menu->FindOrAddSection("PadCrafter", LOCTEXT("Section", "PadCrafter"));
		Section.AddMenuEntry("PadCrafterImport",
			LOCTEXT("Import", "Import PadCrafter URL..."),
			LOCTEXT("ImportTip", "Create or update Enhanced Input assets from a PadCrafter layout."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([]()
			{
				FSlateApplication::Get().AddWindow(SNew(SWindow)
					.Title(LOCTEXT("Title", "Import PadCrafter URL"))
					.ClientSize(FVector2D(900, 650))
					[ SNew(SPadCrafterImportDialog) ]);
			})));
	}
};

IMPLEMENT_MODULE(FPadCrafterBridgeModule, PadCrafterBridge)

#undef LOCTEXT_NAMESPACE
