/*
  TVTest
  Copyright(c) 2008-2020 DBCTRADO

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program; if not, write to the Free Software
  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/


#include "stdafx.h"
#include "TVTest.h"
#include "AppMain.h"
#include "EpgOptions.h"
#include "DialogUtil.h"
#include "DrawUtil.h"
#include "StyleUtil.h"
#include "resource.h"
#include "Common/DebugDef.h"


namespace TVTest
{


CEpgOptions::CEpgOptions()
{
#if 0
	static const TCHAR szEpgDataFolder[] = TEXT("EpgTimerBon\\EpgData");
	PWSTR pszPath;
	if (::SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &pszPath) == S_OK) {
		m_EDCBDataFolder = pszPath;
		m_EDCBDataFolder.Append(szEpgDataFolder);
		::CoTaskMemFree(pszPath);
	}
#endif

	StyleUtil::GetSystemFont(DrawUtil::FontType::Message, &m_EventInfoFont);
}


CEpgOptions::~CEpgOptions()
{
	Destroy();
	Finalize();
}


void CEpgOptions::Finalize()
{
	std::shared_ptr<CEpgFileLoader> Loader;
	{
		std::lock_guard<std::mutex> Lock(m_LoaderLock);
		Loader = std::move(m_EpgFileLoader);
	}
	Loader.reset();
	m_EpgDataStore.Close();
	m_EpgDataLoader.reset();
}


bool CEpgOptions::ReadSettings(CSettings &Settings)
{
	Settings.Read(TEXT("SaveEpgData"), &m_fSaveEpgFile);
	Settings.Read(TEXT("EpgDataFileName"), &m_EpgFileName);
	Settings.Read(TEXT("EpgUpdateWhenStandby"), &m_fUpdateWhenStandby);
	Settings.Read(TEXT("EpgUpdateBSExtended"), &m_fUpdateBSExtended);
	Settings.Read(TEXT("EpgUpdateCSExtended"), &m_fUpdateCSExtended);
	Settings.Read(TEXT("UseEpgData"), &m_fUseEDCBData);
	Settings.Read(TEXT("EpgDataFolder"), &m_EDCBDataFolder);

	int Value;
	if (Settings.Read(TEXT("EpgTimeMode"), &Value)
			&& CheckEnumRange(static_cast<EpgTimeMode>(Value)))
		m_EpgTimeMode = static_cast<EpgTimeMode>(Value);

	Settings.Read(TEXT("EpgSyncEnable"), &m_SyncSettings.fEnable);
	Settings.Read(TEXT("EpgSyncServer"), &m_SyncSettings.Server);
	Settings.Read(TEXT("EpgSyncToken"), &m_SyncSettings.Token);
	Settings.Read(TEXT("EpgSyncName"), &m_SyncSettings.Name);
	if (int Interval; Settings.Read(TEXT("EpgSyncInterval"), &Interval) && (Interval >= 10))
		m_SyncSettings.ScanInterval = static_cast<DWORD>(Interval) * 1000;

	Settings.Read(TEXT("SaveLogoData"), &m_fSaveLogoFile);
	Settings.Read(TEXT("LogoDataFileName"), &m_LogoFileName);

	CLogoManager &LogoManager = GetAppClass().LogoManager;
	bool fSaveLogo;
	if (Settings.Read(TEXT("SaveRawLogo"), &fSaveLogo))
		LogoManager.SetSaveLogo(fSaveLogo);
	if (Settings.Read(TEXT("SaveBmpLogo"), &fSaveLogo))
		LogoManager.SetSaveLogoBmp(fSaveLogo);
	if (bool fForceUpdate; Settings.Read(TEXT("LogoForceUpdate"), &fForceUpdate))
		LogoManager.SetForceUpdate(fForceUpdate);

	TCHAR szLogoDir[MAX_PATH];
	if (Settings.Read(TEXT("LogoDirectory"), szLogoDir, MAX_PATH)) {
		LogoManager.SetLogoDirectory(szLogoDir);
	} else {
		// TVLogoMark のロゴがあれば利用する
		GetAppClass().GetAppDirectory(szLogoDir);
		::PathAppend(szLogoDir, TEXT("Plugins\\Logo"));
		if (::PathIsDirectory(szLogoDir))
			LogoManager.SetLogoDirectory(TEXT(".\\Plugins\\Logo"));
	}

	bool f;
	if (StyleUtil::ReadFontSettings(Settings, TEXT("EventInfoFont"), &m_EventInfoFont, false, &f)) {
		if (!f)
			m_fChanged = true;
	}

	return true;
}


bool CEpgOptions::WriteSettings(CSettings &Settings)
{
	const CLogoManager &LogoManager = GetAppClass().LogoManager;

	Settings.Write(TEXT("SaveEpgData"), m_fSaveEpgFile);
	Settings.Write(TEXT("EpgDataFileName"), m_EpgFileName);
	Settings.Write(TEXT("EpgUpdateWhenStandby"), m_fUpdateWhenStandby);
	Settings.Write(TEXT("EpgUpdateBSExtended"), m_fUpdateBSExtended);
	Settings.Write(TEXT("EpgUpdateCSExtended"), m_fUpdateCSExtended);
	Settings.Write(TEXT("UseEpgData"), m_fUseEDCBData);
	Settings.Write(TEXT("EpgDataFolder"), m_EDCBDataFolder);
	Settings.Write(TEXT("EpgTimeMode"), static_cast<int>(m_EpgTimeMode));

	Settings.Write(TEXT("EpgSyncEnable"), m_SyncSettings.fEnable);
	Settings.Write(TEXT("EpgSyncServer"), m_SyncSettings.Server);
	Settings.Write(TEXT("EpgSyncToken"), m_SyncSettings.Token);
	Settings.Write(TEXT("EpgSyncName"), m_SyncSettings.Name);
	Settings.Write(TEXT("EpgSyncInterval"), static_cast<int>(m_SyncSettings.ScanInterval / 1000));

	Settings.Write(TEXT("SaveLogoData"), m_fSaveLogoFile);
	Settings.Write(TEXT("LogoDataFileName"), m_LogoFileName);
	Settings.Write(TEXT("SaveRawLogo"), LogoManager.GetSaveLogo());
	Settings.Write(TEXT("SaveBmpLogo"), LogoManager.GetSaveLogoBmp());
	Settings.Write(TEXT("LogoForceUpdate"), LogoManager.GetForceUpdate());
	Settings.Write(TEXT("LogoDirectory"), LogoManager.GetLogoDirectory());

	StyleUtil::WriteFontSettings(Settings, TEXT("EventInfoFont"), m_EventInfoFont);

	return true;
}


bool CEpgOptions::Create(HWND hwndOwner)
{
	return CreateDialogWindow(
		hwndOwner,
		GetAppClass().GetResourceInstance(), MAKEINTRESOURCE(IDD_OPTIONS_EPG));
}


bool CEpgOptions::LoadEpgFile(
	LibISDB::EPGDatabase *pEPGDatabase,
	CEpgFileLoadEventHandler *pEventHandler,
	EpgFileLoadFlag Flags)
{
	CEpgDataStore *pEpgDataStore = nullptr;
	CFilePath EpgDataPath;
	bool fLoadEdcbData = false;
	CEpgDataLoader *pEdcbDataLoader = nullptr;
	String EdcbDataFolder;

	if (!!(Flags & EpgFileLoadFlag::EpgData) && m_fSaveEpgFile) {
		if (GetAbsolutePath(m_EpgFileName, &EpgDataPath)) {
			if (EpgDataPath.IsFileExists()) {
				pEpgDataStore = &m_EpgDataStore;
			}
		}
	}

	if (!!(Flags & EpgFileLoadFlag::EdcbData) && m_fUseEDCBData && !m_EDCBDataFolder.empty()) {
		if (GetAbsolutePath(m_EDCBDataFolder, &EdcbDataFolder)) {
			if (::PathIsDirectory(EdcbDataFolder.c_str())) {
				fLoadEdcbData = true;
			}
		}
	}

	if ((pEpgDataStore == nullptr) && !fLoadEdcbData)
		return true;

	// 前回の読み込みが終わってからローダーを作り直す
	// (読み込み中に作り直すと、スレッドが使っている CEpgDataLoader を解放したり、
	//  CEpgFileLoader のデストラクタがスレッドを強制終了したりする)
	std::shared_ptr<CEpgFileLoader> PrevLoader;
	{
		std::lock_guard<std::mutex> Lock(m_LoaderLock);
		PrevLoader = std::move(m_EpgFileLoader);
	}
	if (PrevLoader) {
		if (PrevLoader->IsLoading()) {
			// EDCB のデータはこれから読み直すので、前回の分は途中で切り上げてよい
			if (fLoadEdcbData)
				PrevLoader->AbortEdcbDataLoading();
			PrevLoader->WaitLoading();
		}
		PrevLoader.reset();
	}

	if (fLoadEdcbData) {
		m_EpgDataLoader = std::make_unique<CEpgDataLoader>();
		pEdcbDataLoader = m_EpgDataLoader.get();
	}

	auto Loader = std::make_shared<CEpgFileLoader>();
	if (!Loader->StartLoading(
				pEPGDatabase,
				pEpgDataStore, EpgDataPath,
				pEdcbDataLoader, EdcbDataFolder,
				pEventHandler)) {
		return false;
	}

	{
		std::lock_guard<std::mutex> Lock(m_LoaderLock);
		m_EpgFileLoader = std::move(Loader);
	}

	return true;
}


bool CEpgOptions::IsEpgFileLoading() const
{
	std::shared_ptr<CEpgFileLoader> Loader;
	{
		std::lock_guard<std::mutex> Lock(m_LoaderLock);
		Loader = m_EpgFileLoader;
	}
	return Loader && Loader->IsLoading();
}


bool CEpgOptions::IsEpgDataLoading() const
{
	std::shared_ptr<CEpgFileLoader> Loader;
	{
		std::lock_guard<std::mutex> Lock(m_LoaderLock);
		Loader = m_EpgFileLoader;
	}
	return Loader && Loader->IsEpgDataLoading();
}


bool CEpgOptions::WaitEpgFileLoad(DWORD Timeout, HANDLE hAbortEvent)
{
	std::shared_ptr<CEpgFileLoader> Loader;
	{
		std::lock_guard<std::mutex> Lock(m_LoaderLock);
		Loader = m_EpgFileLoader;
	}
	return !Loader || Loader->WaitLoading(Timeout, hAbortEvent);
}


bool CEpgOptions::SaveEpgFile(LibISDB::EPGDatabase *pEPGDatabase)
{
	bool fOK = true;

	if (m_fSaveEpgFile) {
		String FilePath;

		if (!pEPGDatabase->IsUpdated())
			return true;
		if (!GetAbsolutePath(m_EpgFileName, &FilePath))
			return false;
		if (pEPGDatabase->GetServiceCount() > 0) {
			WaitEpgFileLoad();

			GetAppClass().AddLog(TEXT("EPG データを \"{}\" に保存します..."), FilePath);

			if (m_EpgDataStore.Open(pEPGDatabase, FilePath.c_str())) {
				if (!m_EpgDataStore.Save()) {
					::DeleteFile(FilePath.c_str());
					fOK = false;
				}
			} else {
				fOK = false;
			}
		} else {
			/*
			fOK = ::DeleteFile(FilePath.c_str())
				|| ::GetLastError() == ERROR_FILE_NOT_FOUND;
			*/
		}
	}

	return fOK;
}


bool CEpgOptions::LoadLogoFile()
{
	if (m_fSaveLogoFile && !m_LogoFileName.empty()) {
		CAppMain &App = GetAppClass();
		CLogoManager &LogoManager = App.LogoManager;
		CFilePath FilePath;

		if (!GetAbsolutePath(m_LogoFileName, &FilePath))
			return false;
		if (FilePath.IsFileExists()) {
			App.AddLog(TEXT("ロゴデータを \"{}\" から読み込みます..."), FilePath);
			if (!LogoManager.LoadLogoFile(FilePath.c_str())) {
				App.AddLog(CLogItem::LogType::Error, TEXT("ロゴファイルの読み込みでエラーが発生しました。"));
				return false;
			}
		}

		FilePath += TEXT(".ini");
		if (!FilePath.IsFileExists()) {
			// 以前のバージョンとの互換用
			App.GetAppFilePath(&FilePath);
			FilePath.RenameExtension(TEXT(".logo.ini"));
			if (!FilePath.IsFileExists())
				return false;
		}
		App.AddLog(TEXT("ロゴ設定を \"{}\" から読み込みます..."), FilePath);
		LogoManager.LoadLogoIDMap(FilePath.c_str());
	}

	return true;
}


bool CEpgOptions::SaveLogoFile()
{
	if (m_fSaveLogoFile && !m_LogoFileName.empty()) {
		CAppMain &App = GetAppClass();
		CLogoManager &LogoManager = App.LogoManager;
		CFilePath FilePath;

		if (!GetAbsolutePath(m_LogoFileName, &FilePath))
			return false;
		if (!FilePath.IsFileExists() || LogoManager.IsLogoDataUpdated()) {
			App.AddLog(TEXT("ロゴデータを \"{}\" に保存します..."), FilePath);
			if (!LogoManager.SaveLogoFile(FilePath.c_str())) {
				App.AddLog(CLogItem::LogType::Error, TEXT("ロゴファイルの保存でエラーが発生しました。"));
				return false;
			}
		}

		FilePath += TEXT(".ini");
		if (!FilePath.IsFileExists() || LogoManager.IsLogoIDMapUpdated()) {
			App.AddLog(TEXT("ロゴ設定を \"{}\" に保存します..."), FilePath);
			LogoManager.SaveLogoIDMap(FilePath.c_str());
		}
	}

	return true;
}


// 設定を EPG 共有クライアントに反映する(再起動なしで切り替えられるようにする)
void CEpgOptions::ApplySyncSettings()
{
	CAppMain &App = GetAppClass();

	const bool fWasOpen = App.EpgSyncClient.IsOpen();

	App.EpgSyncClient.Close();

	if (m_SyncSettings.IsValid()) {
		App.EpgSyncClient.SetEventHandler(&App.EpgSyncEventHandler);
		App.EpgSyncClient.Open(&App.EPGDatabase, m_SyncSettings);
	} else if (fWasOpen) {
		App.AddLog(TEXT("EPG 共有を停止しました。"));
	}
}


INT_PTR CEpgOptions::DlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg) {
	case WM_INITDIALOG:
		{
			const CLogoManager &LogoManager = GetAppClass().LogoManager;

			DlgCheckBox_Check(hDlg, IDC_EPGOPTIONS_SAVEEPGFILE, m_fSaveEpgFile);
			EnableDlgItems(
				hDlg, IDC_EPGOPTIONS_EPGFILENAME_LABEL,
				IDC_EPGOPTIONS_EPGFILENAME_BROWSE, m_fSaveEpgFile);
			::SendDlgItemMessage(
				hDlg, IDC_EPGOPTIONS_EPGFILENAME,
				EM_LIMITTEXT, MAX_PATH - 1, 0);
			::SetDlgItemText(hDlg, IDC_EPGOPTIONS_EPGFILENAME, m_EpgFileName.c_str());
			DlgCheckBox_Check(hDlg, IDC_EPGOPTIONS_UPDATEWHENSTANDBY, m_fUpdateWhenStandby);
			DlgCheckBox_Check(hDlg, IDC_EPGOPTIONS_UPDATEBSEXTENDED, m_fUpdateBSExtended);
			DlgCheckBox_Check(hDlg, IDC_EPGOPTIONS_UPDATECSEXTENDED, m_fUpdateCSExtended);
			DlgCheckBox_Check(hDlg, IDC_EPGOPTIONS_USEEPGDATA, m_fUseEDCBData);
			::SendDlgItemMessage(hDlg, IDC_EPGOPTIONS_EPGDATAFOLDER, EM_LIMITTEXT, MAX_PATH - 1, 0);
			::SetDlgItemText(hDlg, IDC_EPGOPTIONS_EPGDATAFOLDER, m_EDCBDataFolder.c_str());
			EnableDlgItems(
				hDlg,
				IDC_EPGOPTIONS_EPGDATAFOLDER_LABEL,
				IDC_EPGOPTIONS_EPGDATAFOLDER_BROWSE,
				m_fUseEDCBData);

			DlgCheckBox_Check(hDlg, IDC_EPGSYNC_ENABLE, m_SyncSettings.fEnable);
			::SetDlgItemText(hDlg, IDC_EPGSYNC_SERVER, m_SyncSettings.Server.c_str());
			::SetDlgItemText(hDlg, IDC_EPGSYNC_TOKEN, m_SyncSettings.Token.c_str());
			::SetDlgItemText(hDlg, IDC_EPGSYNC_NAME, m_SyncSettings.Name.c_str());
			EnableDlgItems(
				hDlg, IDC_EPGSYNC_SERVER_LABEL, IDC_EPGSYNC_NAME,
				m_SyncSettings.fEnable);

			DlgCheckBox_Check(hDlg, IDC_LOGOOPTIONS_SAVEDATA, m_fSaveLogoFile);
			::SendDlgItemMessage(hDlg, IDC_LOGOOPTIONS_DATAFILENAME, EM_LIMITTEXT, MAX_PATH - 1, 0);
			::SetDlgItemText(hDlg, IDC_LOGOOPTIONS_DATAFILENAME, m_LogoFileName.c_str());
			EnableDlgItems(
				hDlg,
				IDC_LOGOOPTIONS_DATAFILENAME_LABEL,
				IDC_LOGOOPTIONS_DATAFILENAME_BROWSE,
				m_fSaveLogoFile);
			DlgCheckBox_Check(hDlg, IDC_LOGOOPTIONS_SAVERAWLOGO, LogoManager.GetSaveLogo());
			DlgCheckBox_Check(hDlg, IDC_LOGOOPTIONS_SAVEBMPLOGO, LogoManager.GetSaveLogoBmp());
			DlgCheckBox_Check(hDlg, IDC_LOGOOPTIONS_FORCEUPDATE, LogoManager.GetForceUpdate());
			::SendDlgItemMessage(hDlg, IDC_LOGOOPTIONS_LOGOFOLDER, EM_LIMITTEXT, MAX_PATH - 1, 0);
			::SetDlgItemText(hDlg, IDC_LOGOOPTIONS_LOGOFOLDER, LogoManager.GetLogoDirectory());

			m_CurEventInfoFont = m_EventInfoFont;
			StyleUtil::SetFontInfoItem(hDlg, IDC_EVENTINFOOPTIONS_FONT_INFO, m_CurEventInfoFont);

			AddControls({
				{IDC_EPGOPTIONS_GROUP,                AlignFlag::Horz},
				{IDC_EPGOPTIONS_EPGFILENAME,          AlignFlag::Horz},
				{IDC_EPGOPTIONS_EPGFILENAME_BROWSE,   AlignFlag::Right},
				{IDC_EPGOPTIONS_EPGDATAFOLDER,        AlignFlag::Horz},
				{IDC_EPGOPTIONS_EPGDATAFOLDER_BROWSE, AlignFlag::Right},
				{IDC_LOGOOPTIONS_GROUP,               AlignFlag::Horz},
				{IDC_LOGOOPTIONS_DATAFILENAME,        AlignFlag::Horz},
				{IDC_LOGOOPTIONS_DATAFILENAME_BROWSE, AlignFlag::Right},
				{IDC_LOGOOPTIONS_LOGOFOLDER,          AlignFlag::Horz},
				{IDC_LOGOOPTIONS_LOGOFOLDER_BROWSE,   AlignFlag::Right},
			});
		}
		return TRUE;

	case WM_COMMAND:
		switch (LOWORD(wParam)) {
		case IDC_EPGOPTIONS_SAVEEPGFILE:
			EnableDlgItemsSyncCheckBox(
				hDlg,
				IDC_EPGOPTIONS_EPGFILENAME_LABEL,
				IDC_EPGOPTIONS_EPGFILENAME_BROWSE,
				IDC_EPGOPTIONS_SAVEEPGFILE);
			return TRUE;

		case IDC_EPGOPTIONS_EPGFILENAME_BROWSE:
			{
				OPENFILENAME ofn;
				TCHAR szFileName[MAX_PATH], szInitialDir[MAX_PATH];

				::GetDlgItemText(
					hDlg, IDC_EPGOPTIONS_EPGFILENAME,
					szFileName, lengthof(szFileName));
				InitOpenFileName(&ofn);
				ofn.hwndOwner = hDlg;
				ofn.lpstrFilter = TEXT("すべてのファイル\0*.*\0");
				ofn.lpstrFile = szFileName;
				ofn.nMaxFile = lengthof(szFileName);
				if (szFileName[0] == '\0' || ::PathIsFileSpec(szFileName)) {
					::GetModuleFileName(nullptr, szInitialDir, lengthof(szInitialDir));
					::PathRemoveFileSpec(szInitialDir);
					ofn.lpstrInitialDir = szInitialDir;
				}
				ofn.lpstrTitle = TEXT("EPGファイル名");
				ofn.Flags = OFN_EXPLORER | OFN_HIDEREADONLY;

				if (FileOpenDialog(&ofn))
					::SetDlgItemText(hDlg, IDC_EPGOPTIONS_EPGFILENAME, szFileName);
			}
			return TRUE;

		case IDC_EPGOPTIONS_USEEPGDATA:
			EnableDlgItemsSyncCheckBox(
				hDlg,
				IDC_EPGOPTIONS_EPGDATAFOLDER_LABEL,
				IDC_EPGOPTIONS_EPGDATAFOLDER_BROWSE,
				IDC_EPGOPTIONS_USEEPGDATA);
			return TRUE;

		case IDC_EPGSYNC_ENABLE:
			EnableDlgItemsSyncCheckBox(
				hDlg,
				IDC_EPGSYNC_SERVER_LABEL,
				IDC_EPGSYNC_NAME,
				IDC_EPGSYNC_ENABLE);
			return TRUE;

		case IDC_EPGOPTIONS_EPGDATAFOLDER_BROWSE:
			{
				TCHAR szFolder[MAX_PATH];

				::GetDlgItemText(hDlg, IDC_EPGOPTIONS_EPGDATAFOLDER, szFolder, lengthof(szFolder));
				if (BrowseFolderDialog(hDlg, szFolder, TEXT("EPGデータのフォルダ")))
					::SetDlgItemText(hDlg, IDC_EPGOPTIONS_EPGDATAFOLDER, szFolder);
			}
			return TRUE;

		case IDC_LOGOOPTIONS_SAVEDATA:
			EnableDlgItemsSyncCheckBox(
				hDlg,
				IDC_LOGOOPTIONS_DATAFILENAME_LABEL,
				IDC_LOGOOPTIONS_DATAFILENAME_BROWSE,
				IDC_LOGOOPTIONS_SAVEDATA);
			return TRUE;

		case IDC_LOGOOPTIONS_DATAFILENAME_BROWSE:
			{
				OPENFILENAME ofn;
				TCHAR szFileName[MAX_PATH], szInitialDir[MAX_PATH];

				::GetDlgItemText(hDlg, IDC_LOGOOPTIONS_DATAFILENAME, szFileName, lengthof(szFileName));
				InitOpenFileName(&ofn);
				ofn.hwndOwner = hDlg;
				ofn.lpstrFilter = TEXT("すべてのファイル\0*.*\0");
				ofn.lpstrFile = szFileName;
				ofn.nMaxFile = lengthof(szFileName);
				if (szFileName[0] == '\0' || ::PathIsFileSpec(szFileName)) {
					::GetModuleFileName(nullptr, szInitialDir, lengthof(szInitialDir));
					::PathRemoveFileSpec(szInitialDir);
					ofn.lpstrInitialDir = szInitialDir;
				}
				ofn.lpstrTitle = TEXT("ロゴファイル名");
				ofn.Flags = OFN_EXPLORER | OFN_HIDEREADONLY;

				if (FileOpenDialog(&ofn))
					::SetDlgItemText(hDlg, IDC_LOGOOPTIONS_DATAFILENAME, szFileName);
			}
			return TRUE;

		case IDC_LOGOOPTIONS_LOGOFOLDER_BROWSE:
			{
				TCHAR szFolder[MAX_PATH];

				::GetDlgItemText(hDlg, IDC_LOGOOPTIONS_LOGOFOLDER, szFolder, lengthof(szFolder));
				if (BrowseFolderDialog(hDlg, szFolder, TEXT("ロゴのフォルダ")))
					::SetDlgItemText(hDlg, IDC_LOGOOPTIONS_LOGOFOLDER, szFolder);
			}
			return TRUE;

		case IDC_EVENTINFOOPTIONS_FONT_CHOOSE:
			if (StyleUtil::ChooseStyleFont(hDlg, &m_CurEventInfoFont))
				StyleUtil::SetFontInfoItem(hDlg, IDC_EVENTINFOOPTIONS_FONT_INFO, m_CurEventInfoFont);
			return TRUE;
		}
		return TRUE;

	case WM_NOTIFY:
		switch (reinterpret_cast<LPNMHDR>(lParam)->code) {
		case PSN_APPLY:
			{
				CLogoManager &LogoManager = GetAppClass().LogoManager;

				m_fSaveEpgFile =
					DlgCheckBox_IsChecked(hDlg, IDC_EPGOPTIONS_SAVEEPGFILE);
				GetDlgItemString(hDlg, IDC_EPGOPTIONS_EPGFILENAME, &m_EpgFileName);
				m_fUpdateWhenStandby =
					DlgCheckBox_IsChecked(hDlg, IDC_EPGOPTIONS_UPDATEWHENSTANDBY);
				m_fUpdateBSExtended =
					DlgCheckBox_IsChecked(hDlg, IDC_EPGOPTIONS_UPDATEBSEXTENDED);
				m_fUpdateCSExtended =
					DlgCheckBox_IsChecked(hDlg, IDC_EPGOPTIONS_UPDATECSEXTENDED);
				const bool fUseEpgData =
					DlgCheckBox_IsChecked(hDlg, IDC_EPGOPTIONS_USEEPGDATA);
				GetDlgItemString(hDlg, IDC_EPGOPTIONS_EPGDATAFOLDER, &m_EDCBDataFolder);
				if (!m_fUseEDCBData && fUseEpgData) {
					m_fUseEDCBData = fUseEpgData;
					CAppMain &App = GetAppClass();
					LoadEpgFile(
						&App.EPGDatabase,
						&App.EpgLoadEventHandler,
						EpgFileLoadFlag::EdcbData);
				}
				m_fUseEDCBData = fUseEpgData;

				const CEpgSyncClient::SyncSettings OldSyncSettings = m_SyncSettings;

				m_SyncSettings.fEnable = DlgCheckBox_IsChecked(hDlg, IDC_EPGSYNC_ENABLE);
				GetDlgItemString(hDlg, IDC_EPGSYNC_SERVER, &m_SyncSettings.Server);
				GetDlgItemString(hDlg, IDC_EPGSYNC_TOKEN, &m_SyncSettings.Token);
				GetDlgItemString(hDlg, IDC_EPGSYNC_NAME, &m_SyncSettings.Name);

				if (m_SyncSettings != OldSyncSettings)
					ApplySyncSettings();

				m_fSaveLogoFile = DlgCheckBox_IsChecked(hDlg, IDC_LOGOOPTIONS_SAVEDATA);
				GetDlgItemString(hDlg, IDC_LOGOOPTIONS_DATAFILENAME, &m_LogoFileName);
				LogoManager.SetSaveLogo(DlgCheckBox_IsChecked(hDlg, IDC_LOGOOPTIONS_SAVERAWLOGO));
				LogoManager.SetSaveLogoBmp(DlgCheckBox_IsChecked(hDlg, IDC_LOGOOPTIONS_SAVEBMPLOGO));
				LogoManager.SetForceUpdate(DlgCheckBox_IsChecked(hDlg, IDC_LOGOOPTIONS_FORCEUPDATE));
				String Path;
				GetDlgItemString(hDlg, IDC_LOGOOPTIONS_LOGOFOLDER, &Path);
				LogoManager.SetLogoDirectory(Path.c_str());

				if (m_EventInfoFont != m_CurEventInfoFont) {
					m_EventInfoFont = m_CurEventInfoFont;
					SetGeneralUpdateFlag(UPDATE_GENERAL_EVENTINFOFONT);
				}

				m_fChanged = true;
			}
			break;
		}
		break;
	}

	return FALSE;
}




CEpgOptions::CEpgFileLoader::~CEpgFileLoader()
{
	if (m_hThread != nullptr) {
		if (::WaitForSingleObject(m_hThread, 0) == WAIT_TIMEOUT) {
			if (m_hAbortEvent != nullptr)
				::SetEvent(m_hAbortEvent);
			::CancelSynchronousIo(m_hThread);
			if (::WaitForSingleObject(m_hThread, 10000) == WAIT_TIMEOUT) {
				TRACE(TEXT("Terminate CEpgFileLoader thread\n"));
				::TerminateThread(m_hThread, -1);
			}
		}
		::CloseHandle(m_hThread);
	}

	if (m_hAbortEvent != nullptr) {
		::CloseHandle(m_hAbortEvent);
		m_hAbortEvent = nullptr;
	}

	if (m_pEpgDataStore != nullptr) {
		m_pEpgDataStore->SetEventHandler(nullptr);
		m_pEpgDataStore = nullptr;
	}
}


bool CEpgOptions::CEpgFileLoader::StartLoading(
	LibISDB::EPGDatabase *pEPGDatabase,
	CEpgDataStore *pEpgDataStore, const String &EpgDataPath,
	CEpgDataLoader *pEdcbDataLoader, const String &EdcbDataFolder,
	CEpgFileLoadEventHandler *pEventHandler)
{
	if (m_hThread != nullptr) {
		if (::WaitForSingleObject(m_hThread, 0) == WAIT_TIMEOUT)
			return false;
		::CloseHandle(m_hThread);
		m_hThread = nullptr;
	}
	if (m_hAbortEvent != nullptr) {
		::CloseHandle(m_hAbortEvent);
		m_hAbortEvent = nullptr;
	}

	m_State = STATE_READY;

	m_pEPGDatabase = pEPGDatabase;
	m_EpgDataPath = EpgDataPath;
	m_pEpgDataStore = pEpgDataStore;
	m_EdcbDataFolder = EdcbDataFolder;
	m_pEdcbDataLoader = pEdcbDataLoader;
	m_pEventHandler = pEventHandler;

	m_hAbortEvent = ::CreateEvent(nullptr, TRUE, FALSE, nullptr);

	m_State = STATE_THREAD_START;
	m_hThread = reinterpret_cast<HANDLE>(::_beginthreadex(nullptr, 0, LoadThread, this, 0, nullptr));
	if (m_hThread == nullptr) {
		m_State = STATE_ERROR;
		return false;
	}

	return true;
}


bool CEpgOptions::CEpgFileLoader::IsLoading()
{
	return m_hThread != nullptr
		&& ::WaitForSingleObject(m_hThread, 0) == WAIT_TIMEOUT;
}


bool CEpgOptions::CEpgFileLoader::IsEpgDataLoading()
{
	if (!IsLoading())
		return false;

	const int State = m_State;

	return (State == STATE_EPG_DATA_LOADING)
		|| (State == STATE_THREAD_START && m_pEpgDataStore != nullptr);
}


bool CEpgOptions::CEpgFileLoader::WaitLoading(DWORD Timeout, HANDLE hAbortEvent)
{
	if (m_hThread != nullptr) {
		if (hAbortEvent != nullptr) {
			const HANDLE Handles[2] = { m_hThread, hAbortEvent };
			const DWORD Result = ::WaitForMultipleObjects(2, Handles, FALSE, Timeout);
			if (Result != WAIT_OBJECT_0)
				return false;
		} else {
			if (::WaitForSingleObject(m_hThread, Timeout) == WAIT_TIMEOUT)
				return false;
		}
	}
	return true;
}


// EDCB のデータの読み込みを途中で切り上げる
// (EpgData の読み込みは中断されず、終わった後で EDCB の読み込みに入らなくなる)
void CEpgOptions::CEpgFileLoader::AbortEdcbDataLoading()
{
	if (m_hAbortEvent != nullptr)
		::SetEvent(m_hAbortEvent);
}


void CEpgOptions::CEpgFileLoader::OnBeginLoading()
{
	m_State = STATE_EPG_DATA_LOADING;
	if (m_pEventHandler != nullptr)
		m_pEventHandler->OnBeginEpgDataLoading();
}


void CEpgOptions::CEpgFileLoader::OnEndLoading(bool fSuccess)
{
	m_State = STATE_EPG_DATA_LOADED;
	if (m_pEventHandler != nullptr)
		m_pEventHandler->OnEndEpgDataLoading(fSuccess);
}


void CEpgOptions::CEpgFileLoader::OnStart()
{
	m_State = STATE_EDCB_DATA_LOADING;
	if (m_pEventHandler != nullptr)
		m_pEventHandler->OnBeginEdcbDataLoading();
}


void CEpgOptions::CEpgFileLoader::OnEnd(bool fSuccess, LibISDB::EPGDatabase *pEPGDatabase)
{
	m_State = STATE_EDCB_DATA_LOADED;
	if (m_pEventHandler != nullptr)
		m_pEventHandler->OnEndEdcbDataLoading(fSuccess, pEPGDatabase);
}


void CEpgOptions::CEpgFileLoader::LoadMain()
{
	if (m_pEpgDataStore != nullptr) {
		GetAppClass().AddLog(TEXT("EPG データを \"{}\" から読み込みます..."), m_EpgDataPath);

		if (m_pEpgDataStore->Open(m_pEPGDatabase, m_EpgDataPath.c_str(), CEpgDataStore::OpenFlag::LoadBackground)) {
			m_pEpgDataStore->SetEventHandler(this);
			m_pEpgDataStore->Load();
			m_pEpgDataStore->SetEventHandler(nullptr);
		}
	}

	if (::WaitForSingleObject(m_hAbortEvent, 0) == WAIT_OBJECT_0)
		return;

	if (m_pEdcbDataLoader != nullptr) {
		GetAppClass().AddLog(TEXT("EDCB の EPG データを \"{}\" から読み込みます..."), m_EdcbDataFolder);

		m_pEdcbDataLoader->Load(m_EdcbDataFolder.c_str(), m_hAbortEvent, this);
	}
}


unsigned int __stdcall CEpgOptions::CEpgFileLoader::LoadThread(void *pParameter)
{
	CEpgFileLoader *pLoader = static_cast<CEpgFileLoader*>(pParameter);

	::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_LOWEST);

	pLoader->LoadMain();

	pLoader->m_State = STATE_THREAD_END;

	return 0;
}


} // namespace TVTest
