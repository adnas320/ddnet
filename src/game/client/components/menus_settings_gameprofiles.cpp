// Profiles of the game settings: sensitivity, binds and every other saved setting of the client, each
// profile is one config file which can be loaded again with one click.
#include "menus.h"

#include <base/io.h>
#include <base/str.h>

#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>
#include <game/client/lineinput.h>
#include <game/client/ui.h>
#include <game/client/ui_listbox.h>

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	constexpr const char *PROFILE_FOLDER = "game_profiles";

	int ProfileScan(const char *pName, int IsDir, int DirType, void *pUser)
	{
		if(!IsDir && str_endswith(pName, ".cfg"))
			static_cast<std::vector<std::string> *>(pUser)->emplace_back(pName, str_length(pName) - 4);
		return 0;
	}

	struct SWriter
	{
		IOHANDLE m_File;
		bool m_Failed = false;

		void Line(const char *pLine)
		{
			if(io_write(m_File, pLine, str_length(pLine)) != (unsigned)str_length(pLine) || !io_write_newline(m_File))
				m_Failed = true;
		}
	};

	// passwords stay out of the files, and so does the window: loading a profile must not move the screen
	bool BelongsIntoProfile(const SConfigVariable *pVariable)
	{
		const char *pName = pVariable->m_pScriptName;
		return (pVariable->m_Flags & CFGFLAG_SAVE) != 0 && !str_find(pName, "password") && !str_find(pName, "token") &&
		       !str_find(pName, "rcon") && !str_startswith(pName, "gfx_");
	}

	void WriteVariable(const SConfigVariable *pVariable, void *pUser)
	{
		if(!BelongsIntoProfile(pVariable))
			return;
		char aLine[4096];
		pVariable->Serialize(aLine, sizeof(aLine));
		static_cast<SWriter *>(pUser)->Line(aLine);
	}

	void ProfilePath(const char *pName, char *pPath, int Size)
	{
		str_format(pPath, Size, "%s/%s.cfg", PROFILE_FOLDER, pName);
	}
}

void CMenus::RenderSettingsGameProfiles(CUIRect MainView)
{
	static std::vector<std::string> s_vProfiles;
	static bool s_Listed = false;
	static int s_Selected = -1;
	static char s_aName[32] = "";
	static CLineInput s_NameInput(s_aName, sizeof(s_aName));
	static char s_aStatus[128] = "";
	static int s_AllowDeleting = 0;

	const auto List = [&]() {
		s_vProfiles.clear();
		Storage()->ListDirectory(IStorage::TYPE_SAVE, PROFILE_FOLDER, ProfileScan, &s_vProfiles);
		std::sort(s_vProfiles.begin(), s_vProfiles.end());
		s_Selected = -1;
		s_Listed = true;
	};
	const auto Save = [&](const char *pName) {
		Storage()->CreateFolder(PROFILE_FOLDER, IStorage::TYPE_SAVE);
		char aPath[IO_MAX_PATH_LENGTH];
		ProfilePath(pName, aPath, sizeof(aPath));
		SWriter Writer{Storage()->OpenFile(aPath, IOFLAG_WRITE, IStorage::TYPE_SAVE)};
		if(!Writer.m_File)
			return false;
		// every setting, also those which are at their default, so loading brings back exactly this state
		ConfigManager()->PossibleConfigVariables("", CFGFLAG_CLIENT, WriteVariable, &Writer);
		Writer.Line("unbindall");
		for(int Modifier = KeyModifier::NONE; Modifier < KeyModifier::COMBINATION_COUNT; Modifier++)
		{
			for(int Key = KEY_FIRST; Key < KEY_LAST; Key++)
			{
				if(!GameClient()->m_Binds.Get(Key, Modifier)[0])
					continue;
				char *pBind = GameClient()->m_Binds.GetKeyBindCommand(Modifier, Key);
				Writer.Line(pBind);
				free(pBind);
			}
		}
		if(io_close(Writer.m_File) != 0)
			Writer.m_Failed = true;
		return !Writer.m_Failed;
	};

	if(!s_Listed)
		List();

	CUIRect Row, Label, Button;
	MainView.HSplitTop(20.0f, &Row, &MainView);
	Ui()->DoLabel(&Row, "Профиль хранит сенсу, бинды и остальные настройки игры. Пароли и параметры окна не сохраняются.", 13.0f, TEXTALIGN_ML);
	MainView.HSplitTop(8.0f, nullptr, &MainView);

	// name and save
	MainView.HSplitTop(24.0f, &Row, &MainView);
	Row.VSplitLeft(80.0f, &Label, &Row);
	Ui()->DoLabel(&Label, "Название:", 14.0f, TEXTALIGN_ML);
	Row.VSplitLeft(220.0f, &Button, &Row);
	s_NameInput.SetEmptyText("мой профиль");
	Ui()->DoEditBox(&s_NameInput, &Button, 14.0f);
	Row.VSplitLeft(10.0f, nullptr, &Row);
	Row.VSplitLeft(200.0f, &Button, &Row);
	static CButtonContainer s_SaveButton;
	if(DoButton_Menu(&s_SaveButton, "Сохранить текущие", 0, &Button))
	{
		char aName[32];
		str_copy(aName, s_aName[0] ? s_aName : "профиль");
		str_sanitize_filename(aName);
		const bool Saved = Save(aName);
		str_format(s_aStatus, sizeof(s_aStatus), Saved ? "Сохранён профиль «%s»" : "Не удалось сохранить «%s»", aName);
		List();
	}
	MainView.HSplitTop(6.0f, nullptr, &MainView);
	MainView.HSplitTop(20.0f, &Row, &MainView);
	Ui()->DoLabel(&Row, s_aStatus, 13.0f, TEXTALIGN_ML);
	MainView.HSplitTop(6.0f, nullptr, &MainView);

	// load and delete
	CUIRect Bottom;
	MainView.HSplitBottom(24.0f, &MainView, &Bottom);
	const bool Valid = s_Selected >= 0 && s_Selected < (int)s_vProfiles.size();
	Bottom.VSplitLeft(200.0f, &Button, &Bottom);
	static CButtonContainer s_LoadButton;
	if(DoButton_Menu(&s_LoadButton, "Загрузить выбранный", 0, &Button) && Valid)
	{
		char aPath[IO_MAX_PATH_LENGTH];
		ProfilePath(s_vProfiles[s_Selected].c_str(), aPath, sizeof(aPath));
		const bool Done = Console()->ExecuteFile(aPath, IConsole::CLIENT_ID_UNSPECIFIED, true, IStorage::TYPE_SAVE);
		str_format(s_aStatus, sizeof(s_aStatus), Done ? "Загружен профиль «%s»" : "Не удалось загрузить «%s»", s_vProfiles[s_Selected].c_str());
	}
	Bottom.VSplitLeft(20.0f, nullptr, &Bottom);
	Bottom.VSplitLeft(180.0f, &Button, &Bottom);
	if(DoButton_CheckBox(&s_AllowDeleting, "Разрешить удаление", s_AllowDeleting, &Button))
		s_AllowDeleting ^= 1;
	if(s_AllowDeleting)
	{
		Bottom.VSplitLeft(10.0f, nullptr, &Bottom);
		Bottom.VSplitLeft(180.0f, &Button, &Bottom);
		static CButtonContainer s_DeleteButton;
		if(DoButton_Menu(&s_DeleteButton, "Удалить выбранный", 0, &Button) && Valid)
		{
			char aPath[IO_MAX_PATH_LENGTH];
			ProfilePath(s_vProfiles[s_Selected].c_str(), aPath, sizeof(aPath));
			Storage()->RemoveFile(aPath, IStorage::TYPE_SAVE);
			str_copy(s_aStatus, "Профиль удалён");
			List();
		}
	}
	MainView.HSplitBottom(8.0f, &MainView, nullptr);

	MainView.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 10.0f);
	MainView.Margin(5.0f, &MainView);
	static CListBox s_ListBox;
	s_ListBox.DoStart(26.0f, s_vProfiles.size(), 1, 3, s_Selected, &MainView);
	for(size_t i = 0; i < s_vProfiles.size(); i++)
	{
		const CListboxItem Item = s_ListBox.DoNextItem(&s_vProfiles[i], s_Selected == (int)i);
		if(!Item.m_Visible)
			continue;
		CUIRect Entry;
		Item.m_Rect.VMargin(10.0f, &Entry);
		Ui()->DoLabel(&Entry, s_vProfiles[i].c_str(), 15.0f, TEXTALIGN_ML);
	}
	const int Selected = s_ListBox.DoEnd();
	if(Selected != s_Selected && Selected >= 0 && Selected < (int)s_vProfiles.size())
		s_NameInput.Set(s_vProfiles[Selected].c_str());
	s_Selected = Selected;
}
