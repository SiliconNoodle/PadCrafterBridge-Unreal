#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PadCrafterCore.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPadCrafterRoundTripTest, "PadCrafterBridge.RoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPadCrafterRoundTripTest::RunTest(const FString& Parameters)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PadCrafterBridge"));
	if (!TestTrue(TEXT("Plugin found"), Plugin.IsValid()))
	{
		return false;
	}

	const FString Folder = Plugin->GetBaseDir() / TEXT("Resources/Samples");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.txt")), true, false);
	TestTrue(TEXT("Samples found"), Files.Num() > 0);

	for (const FString& File : Files)
	{
		FString Url;
		if (!TestTrue(File + TEXT(" loads"), FFileHelper::LoadFileToString(Url, *(Folder / File))))
		{
			continue;
		}
		Url.TrimStartAndEndInline();

		const FTCHARToUTF8 Utf8(*Url);
		const std::string Source(Utf8.Get(), Utf8.Length());
		PadCrafterCore::Layout Layout;
		TestTrue(File + TEXT(" parses"), PadCrafterCore::Parse(Source, Layout));
		TestTrue(File + TEXT(" rebuilds exactly"), PadCrafterCore::Build(Layout) == Source);
	}
	return true;
}

#endif
