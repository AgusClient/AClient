#include <chrono>
#include <cinttypes>
#include "aclient_gameskins.h"
#include "aclient_backend.h"

#include <base/io.h>
#include <base/math.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/console.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/shared/json.h>
#include <engine/shared/linereader.h>
#include <engine/storage.h>
#include <game/client/gameclient.h>
#include <game/version.h>
#include <generated/client_data.h>

static void TrimPlayerName(const char *pSrc, char *pDst, int DstSize)
{
	if(!pDst || DstSize <= 0)
		return;
	pDst[0] = '\0';
	if(!pSrc)
		return;

	while(*pSrc == ' ' || *pSrc == '\t' || *pSrc == '\r' || *pSrc == '\n')
		++pSrc;

	str_copy(pDst, pSrc, DstSize);
	int Len = str_length(pDst);
	while(Len > 0 && (pDst[Len - 1] == ' ' || pDst[Len - 1] == '\t' || pDst[Len - 1] == '\r' || pDst[Len - 1] == '\n'))
	{
		pDst[Len - 1] = '\0';
		--Len;
	}
}

CAClientGameSkins::CAClientGameSkins() :
	m_PendingAnnounce(false),
	m_LastActivePlayerCount(0),
	m_LastPresenceRefreshTime(0),
	m_LastPresenceAnnounceTime(0),
	m_LastRenderCheckTime(0),
	m_ServerJoinTime(0),
	m_InitialDownloadPhase(false),
	m_WasFrozen(false),
	m_BlacklistLoaded(false),
	m_SkinUsersRevision(0)
{
	m_aLastServerAddress[0] = '\0';
	m_aLastAnnouncedPlayer[0] = '\0';
	m_aLastAnnouncedDummy[0] = '\0';
	m_aLastAnnouncedSkin[0] = '\0';
	m_aLastAnnouncedEntities[0] = '\0';
	m_aLastAnnouncedDummyEntities[0] = '\0';
}

CAClientGameSkins::~CAClientGameSkins()
{
	if(m_pPresenceRequest)
		m_pPresenceRequest->Abort();
	if(m_pPresencePostRequest)
		m_pPresencePostRequest->Abort();
	if(m_pDownloadRequest)
		m_pDownloadRequest->Abort();
	if(m_pDownloadEntitiesRequest)
		m_pDownloadEntitiesRequest->Abort();
	// GPU textures are unloaded in OnShutdown() while IGraphics is still alive.
	// Never call Graphics() or GameClient() here because they may already be destroyed.
	m_mLoadedGameSkins.clear();
	m_mLoadedEntitiesTextures.clear();
	if(m_FallbackGameImage.has_value())
	{
		m_FallbackGameImage->Free();
		m_FallbackGameImage.reset();
	}
}

void CAClientGameSkins::OnInit()
{
	EnsureBlacklistLoaded();
	UpdateActiveSkinUsers();

	// Limpiar registros huerfanos al iniciar el cliente
	const char *pPlayerName = g_Config.m_PlayerName;
	if(pPlayerName && pPlayerName[0])
	{
		char aTrimmed[MAX_NAME_LENGTH];
		TrimPlayerName(pPlayerName, aTrimmed, sizeof(aTrimmed));
		if(aTrimmed[0] != '\0')
		{
			SendPresenceLeave("all", aTrimmed);
		}
	}
}

void CAClientGameSkins::EnsureBlacklistLoaded()
{
	if(m_BlacklistLoaded || !Storage())
		return;
	LoadBlacklist();
}

void CAClientGameSkins::LoadBlacklist()
{
	m_sBlacklistedGameSkins.clear();
	if(!Storage())
		return;

	IOHANDLE File = Storage()->OpenFile("gameskin_blacklist.txt", IOFLAG_READ, IStorage::TYPE_ALL);
	if(File)
	{
		CLineReader LineReader;
		if(LineReader.OpenFile(File))
		{
			while(const char *pLine = LineReader.Get())
			{
				if(!pLine || pLine[0] == '\0' || pLine[0] == '#')
					continue;
				char aName[128];
				str_copy(aName, pLine);
				str_clean_whitespaces(aName);
				if(aName[0] != '\0')
					m_sBlacklistedGameSkins.insert(aName);
			}
		}
	}
	m_BlacklistLoaded = true;
}

void CAClientGameSkins::SaveBlacklist()
{
	if(!Storage())
		return;

	IOHANDLE File = Storage()->OpenFile("gameskin_blacklist.txt", IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return;

	for(const auto &SkinName : m_sBlacklistedGameSkins)
	{
		io_write(File, SkinName.c_str(), SkinName.length());
		io_write_newline(File);
	}
	io_close(File);
}

bool CAClientGameSkins::IsGameSkinBlacklisted(const char *pName) const
{
	if(!pName || !pName[0])
		return false;
	const_cast<CAClientGameSkins *>(this)->EnsureBlacklistLoaded();
	return m_sBlacklistedGameSkins.find(pName) != m_sBlacklistedGameSkins.end();
}

void CAClientGameSkins::SetGameSkinBlacklisted(const char *pName, bool Blacklist)
{
	if(!pName || !pName[0] || str_comp(pName, "default") == 0)
		return;

	EnsureBlacklistLoaded();

	if(Blacklist)
	{
		m_sBlacklistedGameSkins.insert(pName);
		auto it = m_mLoadedGameSkins.find(pName);
		if(it != m_mLoadedGameSkins.end())
		{
			UnloadSkin(it->second);
			m_mLoadedGameSkins.erase(it);
		}
	}
	else
	{
		auto itBlk = m_sBlacklistedGameSkins.find(pName);
		if(itBlk != m_sBlacklistedGameSkins.end())
			m_sBlacklistedGameSkins.erase(itBlk);
	}

	SaveBlacklist();
	UpdateAllPlayerSkins();

	if(Blacklist && str_comp(g_Config.m_ClAssetGame, pName) == 0)
	{
		str_copy(g_Config.m_ClAssetGame, "default");
		GameClient()->LoadGameSkin(g_Config.m_ClAssetGame);
	}
}

void CAClientGameSkins::ToggleGameSkinBlacklist(const char *pName)
{
	EnsureBlacklistLoaded();
	SetGameSkinBlacklisted(pName, !IsGameSkinBlacklisted(pName));
}

void CAClientGameSkins::EnsureEntitiesBlacklistLoaded()
{
	if(m_EntitiesBlacklistLoaded)
		return;
	m_EntitiesBlacklistLoaded = true;
	m_sBlacklistedEntities.clear();
	if(!Storage())
		return;
	IOHANDLE File = Storage()->OpenFile("entities_blacklist.txt", IOFLAG_READ, IStorage::TYPE_ALL);
	if(!File)
		return;
	CLineReader LineReader;
	if(LineReader.OpenFile(File))
	{
		while(const char *pLine = LineReader.Get())
		{
			if(!pLine || pLine[0] == '\0' || pLine[0] == '#')
				continue;
			char aName[128];
			str_copy(aName, pLine);
			str_clean_whitespaces(aName);
			if(aName[0] != '\0')
				m_sBlacklistedEntities.insert(aName);
		}
	}
}

void CAClientGameSkins::SaveEntitiesBlacklist()
{
	if(!Storage())
		return;
	IOHANDLE File = Storage()->OpenFile("entities_blacklist.txt", IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return;
	for(const auto &Name : m_sBlacklistedEntities)
	{
		io_write(File, Name.c_str(), Name.length());
		io_write_newline(File);
	}
	io_close(File);
}

bool CAClientGameSkins::IsEntitiesBlacklisted(const char *pName) const
{
	if(!pName || !pName[0])
		return false;
	const_cast<CAClientGameSkins *>(this)->EnsureEntitiesBlacklistLoaded();
	return m_sBlacklistedEntities.find(pName) != m_sBlacklistedEntities.end();
}

void CAClientGameSkins::SetEntitiesBlacklisted(const char *pName, bool Blacklist)
{
	if(!pName || !pName[0] || str_comp(pName, "default") == 0)
		return;

	EnsureEntitiesBlacklistLoaded();

	if(Blacklist)
	{
		m_sBlacklistedEntities.insert(pName);
		auto it = m_mLoadedEntitiesTextures.find(pName);
		if(it != m_mLoadedEntitiesTextures.end())
		{
			if(GameClient())
			{
				GameClient()->m_Players.ClearQueuedHookedTiles();
				for(int i = 0; i < MAX_CLIENTS; ++i)
				{
					if(GameClient()->m_aClients[i].m_CustomEntitiesTexture.Id() == it->second.Id())
						GameClient()->m_aClients[i].m_CustomEntitiesTexture = IGraphics::CTextureHandle();
				}
			}
			Graphics()->UnloadTexture(&it->second);
			m_mLoadedEntitiesTextures.erase(it);
		}
	}
	else
	{
		auto itBlk = m_sBlacklistedEntities.find(pName);
		if(itBlk != m_sBlacklistedEntities.end())
			m_sBlacklistedEntities.erase(itBlk);
	}

	SaveEntitiesBlacklist();
	UpdateAllPlayerSkins();

	if(Blacklist && str_comp(g_Config.m_ClAssetsEntities, pName) == 0)
	{
		str_copy(g_Config.m_ClAssetsEntities, "default");
		GameClient()->m_MapImages.ChangeEntitiesPath(g_Config.m_ClAssetsEntities);
	}
}

void CAClientGameSkins::ToggleEntitiesBlacklist(const char *pName)
{
	EnsureEntitiesBlacklistLoaded();
	SetEntitiesBlacklisted(pName, !IsEntitiesBlacklisted(pName));
}

const char *CAClientGameSkins::GetPlayerGameSkinName(int ClientId) const
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return nullptr;
	const auto &ClientData = GameClient()->m_aClients[ClientId];
	if(!ClientData.m_Active || ClientData.m_aCustomGameSkinName[0] == '\0' || str_comp(ClientData.m_aCustomGameSkinName, "default") == 0)
		return nullptr;
	return ClientData.m_aCustomGameSkinName;
}

const char *CAClientGameSkins::GetPlayerEntitiesName(int ClientId) const
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return nullptr;
	const auto &ClientData = GameClient()->m_aClients[ClientId];
	if(!ClientData.m_Active || ClientData.m_aCustomEntitiesName[0] == '\0' || str_comp(ClientData.m_aCustomEntitiesName, "default") == 0)
		return nullptr;
	return ClientData.m_aCustomEntitiesName;
}

bool CAClientGameSkins::CopyPlayerGameSkin(int ClientId)
{
	const char *pSkinName = GetPlayerGameSkinName(ClientId);
	if(!pSkinName || !pSkinName[0])
	{
		GameClient()->Echo("[AClient] Este jugador no tiene un gameskin personalizado activo.");
		return false;
	}
	if(IsGameSkinBlacklisted(pSkinName))
		SetGameSkinBlacklisted(pSkinName, false);
	GetOrLoadGameSkin(pSkinName);
	str_copy(g_Config.m_ClAssetGame, pSkinName);
	GameClient()->LoadGameSkin(g_Config.m_ClAssetGame);
	UpdateAllPlayerSkins();
	RefreshPresence(true);
	char aBuf[192];
	str_format(aBuf, sizeof(aBuf), "[AClient] Gameskin copiado: %s", pSkinName);
	GameClient()->Echo(aBuf);
	return true;
}

bool CAClientGameSkins::CopyPlayerEntities(int ClientId)
{
	const char *pEntitiesName = GetPlayerEntitiesName(ClientId);
	if(!pEntitiesName || !pEntitiesName[0])
	{
		GameClient()->Echo("[AClient] Este jugador no tiene entities personalizadas activas.");
		return false;
	}
	if(IsEntitiesBlacklisted(pEntitiesName))
		SetEntitiesBlacklisted(pEntitiesName, false);
	GetOrLoadEntitiesTexture(pEntitiesName);
	str_copy(g_Config.m_ClAssetsEntities, pEntitiesName);
	GameClient()->m_MapImages.ChangeEntitiesPath(g_Config.m_ClAssetsEntities);
	UpdateAllPlayerSkins();
	RefreshPresence(true);
	char aBuf[192];
	str_format(aBuf, sizeof(aBuf), "[AClient] Entities copiadas: %s", pEntitiesName);
	GameClient()->Echo(aBuf);
	return true;
}

void CAClientGameSkins::UpdateActiveSkinUsers()
{
	std::map<std::string, std::vector<std::string>> UsersPerSkin;

	if(Client()->State() == IClient::STATE_ONLINE)
	{
		for(int i = 0; i < MAX_CLIENTS; ++i)
		{
			if(!GameClient()->m_aClients[i].m_Active)
				continue;

			const bool IsLocal = (i == GameClient()->m_Snap.m_LocalClientId);
			const char *pPlayerName = GameClient()->m_aClients[i].m_aName;

			if(IsLocal)
			{
				if(g_Config.m_ClAssetGame[0] && str_comp(g_Config.m_ClAssetGame, "default") != 0)
				{
					std::string DisplayName = pPlayerName[0] ? (std::string(pPlayerName) + " (Tú)") : "Tú";
					UsersPerSkin[g_Config.m_ClAssetGame].push_back(DisplayName);
				}
				continue;
			}

			std::string SkinName;
			auto it = m_mRemotePlayerGameSkins.find(pPlayerName);
			if(it == m_mRemotePlayerGameSkins.end())
			{
				char aTrimmed[MAX_NAME_LENGTH];
				TrimPlayerName(pPlayerName, aTrimmed, sizeof(aTrimmed));
				if(aTrimmed[0] != '\0')
					it = m_mRemotePlayerGameSkins.find(aTrimmed);
			}
			if(it != m_mRemotePlayerGameSkins.end() && !it->second.empty())
			{
				SkinName = it->second;
			}
			else if(GameClient()->m_aClients[i].m_aCustomGameSkinName[0] != '\0')
			{
				SkinName = GameClient()->m_aClients[i].m_aCustomGameSkinName;
			}

			if(!SkinName.empty() && str_comp(SkinName.c_str(), "default") != 0)
			{
				UsersPerSkin[SkinName].push_back(pPlayerName);
			}
		}
	}
	else
	{
		if(g_Config.m_ClAssetGame[0] && str_comp(g_Config.m_ClAssetGame, "default") != 0)
		{
			std::string DisplayName = g_Config.m_PlayerName[0] ? (std::string(g_Config.m_PlayerName) + " (Tú)") : "Tú";
			UsersPerSkin[g_Config.m_ClAssetGame].push_back(DisplayName);
		}
	}

	std::map<std::string, std::string> NewResult;
	for(const auto &Pair : UsersPerSkin)
	{
		const auto &Users = Pair.second;
		if(Users.empty())
			continue;

		char aBuf[128];
		if(Users.size() == 1)
			str_format(aBuf, sizeof(aBuf), "%s", Users[0].c_str());
		else if(Users.size() == 2)
			str_format(aBuf, sizeof(aBuf), "%s, %s", Users[0].c_str(), Users[1].c_str());
		else
			str_format(aBuf, sizeof(aBuf), "%s, %s (+%d)", Users[0].c_str(), Users[1].c_str(), (int)Users.size() - 2);

		NewResult[Pair.first] = aBuf;
	}

	if(NewResult != m_mActiveSkinUsers)
	{
		m_mActiveSkinUsers = std::move(NewResult);
		m_SkinUsersRevision++;
	}
}

bool CAClientGameSkins::GetSkinUsers(const char *pSkinName, char *pOutBuf, int OutBufSize, int *pOutCount) const
{
	if(pOutCount)
		*pOutCount = 0;
	if(pOutBuf && OutBufSize > 0)
		pOutBuf[0] = '\0';

	if(!pSkinName || !pSkinName[0])
		return false;

	auto it = m_mActiveSkinUsers.find(pSkinName);
	if(it == m_mActiveSkinUsers.end() || it->second.empty())
		return false;

	if(pOutBuf && OutBufSize > 0)
		str_copy(pOutBuf, it->second.c_str(), OutBufSize);
	if(pOutCount)
		*pOutCount = 1;
	return true;
}

bool CAClientGameSkins::IsGameSkinInUse(const char *pSkinName) const
{
	if(!pSkinName || !pSkinName[0])
		return false;
	return m_mActiveSkinUsers.find(pSkinName) != m_mActiveSkinUsers.end();
}

void CAClientGameSkins::OnStateChange(int NewState, int OldState)
{
	if(NewState == IClient::STATE_ONLINE)
	{
		m_PendingAnnounce = true;
		m_ServerJoinTime = time_get();
		m_InitialDownloadPhase = true;
		m_WasFrozen = false;
	}
	else if(OldState == IClient::STATE_ONLINE || NewState < IClient::STATE_ONLINE)
	{
		// Covers disconnect, switching to demo playback, and quitting (STATE_QUITTING > STATE_ONLINE)
		if(m_aLastServerAddress[0] != '\0')
		{
			if(m_aLastAnnouncedPlayer[0] != '\0')
				SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedPlayer);
			if(m_aLastAnnouncedDummy[0] != '\0')
				SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedDummy);
		}
		OnReset();
	}
}

void CAClientGameSkins::OnShutdown()
{
	// Game closing: make sure the presence rows are removed (the HTTP engine flushes pending requests on shutdown)
	if(m_aLastServerAddress[0] != '\0')
	{
		if(m_aLastAnnouncedPlayer[0] != '\0')
			SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedPlayer);
		if(m_aLastAnnouncedDummy[0] != '\0')
			SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedDummy);
		m_aLastServerAddress[0] = '\0';
		m_aLastAnnouncedPlayer[0] = '\0';
		m_aLastAnnouncedDummy[0] = '\0';
	}
	FreeAllGameSkins();
}

void CAClientGameSkins::OnReset()
{
	if(m_pPresenceRequest)
	{
		m_pPresenceRequest->Abort();
		m_pPresenceRequest = nullptr;
	}
	if(m_pPresencePostRequest)
	{
		m_pPresencePostRequest->Abort();
		m_pPresencePostRequest = nullptr;
	}
	if(m_pDownloadRequest)
	{
		m_pDownloadRequest->Abort();
		m_pDownloadRequest = nullptr;
	}
	m_DownloadingSkinName.clear();
	if(m_pDownloadEntitiesRequest)
	{
		m_pDownloadEntitiesRequest->Abort();
		m_pDownloadEntitiesRequest = nullptr;
	}
	m_DownloadingEntitiesName.clear();
	if(m_sFailedEntities.size() >= 256)
		m_sFailedEntities.clear();
	m_mRemotePlayerGameSkins.clear();
	m_sRemoteAClientPlayers.clear();
	m_mRemotePlayerVersions.clear();
	m_mActiveSkinUsers.clear();
	m_SkinUsersRevision++;

	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		GameClient()->m_aClients[i].m_pCustomGameSkin = nullptr;
		GameClient()->m_aClients[i].m_aCustomGameSkinName[0] = '\0';
		GameClient()->m_aClients[i].m_aCustomEntitiesName[0] = '\0';
		GameClient()->m_aClients[i].m_CustomEntitiesTexture = IGraphics::CTextureHandle();
		GameClient()->m_aClients[i].m_IsAClient = false;
		GameClient()->m_aClients[i].m_aAClientVersion[0] = '\0';
	}

	FreeAllGameSkins();
	if(m_sFailedSkins.size() >= 256)
		m_sFailedSkins.clear();
	m_sMissingOnDiskSkins.clear();
	m_sMissingOnDiskEntities.clear();
	m_LastDownloadFinishTime = 0;
	m_LastGpuLoadTime = 0;
	m_mRemotePlayerEntities.clear();
	m_mManualEntities.clear();
	m_PendingAnnounce = false;
	m_aLastServerAddress[0] = '\0';
	m_aLastAnnouncedPlayer[0] = '\0';
	m_aLastAnnouncedDummy[0] = '\0';
	m_aLastAnnouncedSkin[0] = '\0';
	m_aLastAnnouncedEntities[0] = '\0';
	m_aLastAnnouncedDummyEntities[0] = '\0';
	m_LastActivePlayerCount = 0;
	m_LastPresenceRefreshTime = 0;
	m_LastPresenceAnnounceTime = 0;
	m_LastPresencePostTime = 0;
	m_LastPresencePayload.clear();
	m_LastRenderCheckTime = 0;
	++m_AssetsScanVersion;
	m_ServerJoinTime = 0;
	m_InitialDownloadPhase = false;
	m_WasFrozen = false;
}

void CAClientGameSkins::UnloadSkin(SClientGameSkin &Skin)
{
	if(Skin.m_SpriteHookHead.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteHookHead);
	if(Skin.m_SpriteHookChain.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteHookChain);

	if(Skin.m_SpriteWeaponHammer.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponHammer);
	if(Skin.m_SpriteWeaponGun.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponGun);
	if(Skin.m_SpriteWeaponShotgun.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponShotgun);
	if(Skin.m_SpriteWeaponGrenade.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponGrenade);
	if(Skin.m_SpriteWeaponLaser.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponLaser);
	if(Skin.m_SpriteWeaponNinja.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponNinja);

	if(Skin.m_SpriteWeaponHammerCursor.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponHammerCursor);
	if(Skin.m_SpriteWeaponGunCursor.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponGunCursor);
	if(Skin.m_SpriteWeaponShotgunCursor.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponShotgunCursor);
	if(Skin.m_SpriteWeaponGrenadeCursor.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponGrenadeCursor);
	if(Skin.m_SpriteWeaponNinjaCursor.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponNinjaCursor);
	if(Skin.m_SpriteWeaponLaserCursor.IsValid())
		Graphics()->UnloadTexture(&Skin.m_SpriteWeaponLaserCursor);

	for(auto &SpriteWeaponCursor : Skin.m_aSpriteWeaponCursors)
		SpriteWeaponCursor = IGraphics::CTextureHandle();

	for(auto &SpriteWeapon : Skin.m_aSpriteWeapons)
		SpriteWeapon = IGraphics::CTextureHandle();

	for(int i = 0; i < 3; ++i)
	{
		if(Skin.m_aSpriteWeaponGunMuzzles[i].IsValid())
			Graphics()->UnloadTexture(&Skin.m_aSpriteWeaponGunMuzzles[i]);
		if(Skin.m_aSpriteWeaponShotgunMuzzles[i].IsValid())
			Graphics()->UnloadTexture(&Skin.m_aSpriteWeaponShotgunMuzzles[i]);
		if(Skin.m_aaSpriteWeaponNinjaMuzzles[i].IsValid())
			Graphics()->UnloadTexture(&Skin.m_aaSpriteWeaponNinjaMuzzles[i]);
	}

	for(int w = 0; w < 6; ++w)
	{
		for(int m = 0; m < 3; ++m)
			Skin.m_aaSpriteWeaponsMuzzles[w][m] = IGraphics::CTextureHandle();
	}
}

void CAClientGameSkins::FreeAllGameSkins()
{
	if(GameClient())
		GameClient()->m_Players.ClearQueuedHookedTiles();

	ResetPendingGameSkinLoad(true);

	for(auto &Pair : m_mLoadedGameSkins)
	{
		UnloadSkin(Pair.second);
	}
	m_mLoadedGameSkins.clear();

	for(auto &Pair : m_mLoadedEntitiesTextures)
	{
		if(Pair.second.IsValid() && !Pair.second.IsNullTexture())
			Graphics()->UnloadTexture(&Pair.second);
	}
	m_mLoadedEntitiesTextures.clear();

	if(GameClient())
	{
		for(int i = 0; i < MAX_CLIENTS; ++i)
		{
			GameClient()->m_aClients[i].m_CustomEntitiesTexture = IGraphics::CTextureHandle();
		}
	}
}

bool CAClientGameSkins::FindGameSkinFile(const char *pName, char *pOutPath, int OutPathSize)
{
	if(!pName || !pName[0])
		return false;

	for(const char *p = pName; *p; ++p)
	{
		if(*p == '/' || *p == '\\' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '|')
			return false;
	}
	if(str_find(pName, ".."))
		return false;

	// 1. assets/game/<name>.png
	str_format(pOutPath, OutPathSize, "assets/game/%s.png", pName);
	if(Storage()->FileExists(pOutPath, IStorage::TYPE_ALL))
		return true;

	// 2. assets/game/<name>/game.png
	str_format(pOutPath, OutPathSize, "assets/game/%s/game.png", pName);
	if(Storage()->FileExists(pOutPath, IStorage::TYPE_ALL))
		return true;

	// 3. downloaded_gameskins/<name>.png
	str_format(pOutPath, OutPathSize, "downloaded_gameskins/%s.png", pName);
	if(Storage()->FileExists(pOutPath, IStorage::TYPE_ALL))
		return true;

	// 4. downloadedgameskins/<name>.png
	str_format(pOutPath, OutPathSize, "downloadedgameskins/%s.png", pName);
	if(Storage()->FileExists(pOutPath, IStorage::TYPE_ALL))
		return true;

	return false;
}

bool CAClientGameSkins::IsLocalPlayerFrozen() const
{
	if(!GameClient())
		return false;
	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	if(LocalId < 0 || LocalId >= MAX_CLIENTS)
		return false;
	return GameClient()->IsPlayerFrozen(LocalId);
}

bool CAClientGameSkins::CanDownloadGameskins() const
{
	if(!g_Config.m_ClDownloadGameskins)
		return false;
	if(Client()->State() != IClient::STATE_ONLINE)
		return false;

	const bool OptInitial = g_Config.m_AcGameskinDownloadInitial != 0;
	const bool OptFrozen = g_Config.m_AcGameskinDownloadFrozen != 0;

	if(!OptInitial && !OptFrozen)
		return true;

	bool InInitial = false;
	if(OptInitial && m_InitialDownloadPhase)
	{
		if(m_ServerJoinTime > 0 && (time_get() - m_ServerJoinTime) < time_freq() * 20)
			InInitial = true;
		else
			const_cast<CAClientGameSkins *>(this)->m_InitialDownloadPhase = false;
	}

	bool IsFrozen = false;
	if(OptFrozen)
	{
		IsFrozen = IsLocalPlayerFrozen();
	}

	if(OptInitial && OptFrozen)
		return InInitial || IsFrozen;
	if(OptInitial)
		return InInitial;
	if(OptFrozen)
		return IsFrozen;

	return true;
}

void CAClientGameSkins::StartDownload(const char *pSkinName)
{
	if(!CanDownloadGameskins())
		return;
	if(m_pDownloadRequest || m_pDownloadEntitiesRequest)
		return;
	const int64_t Now = time_get();
	if(m_LastDownloadFinishTime > 0 && (Now - m_LastDownloadFinishTime) < time_freq() / 2)
		return;
	if(!pSkinName || !pSkinName[0] || str_comp(pSkinName, "default") == 0)
		return;
	if(IsGameSkinBlacklisted(pSkinName))
		return;
	if(m_sFailedSkins.find(pSkinName) != m_sFailedSkins.end())
		return;

	Storage()->CreateFolder("downloaded_gameskins", IStorage::TYPE_SAVE);

	char aEscaped[128];
	EscapeUrl(aEscaped, sizeof(aEscaped), pSkinName);

	char aUrl[512];
	str_format(aUrl, sizeof(aUrl), "%s%s.png", g_Config.m_ClGameskinDownloadUrl, aEscaped);

	char aDest[128];
	str_format(aDest, sizeof(aDest), "downloaded_gameskins/%s.png", pSkinName);

	m_pDownloadRequest = HttpGetFile(aUrl, Storage(), aDest, IStorage::TYPE_SAVE);
	m_pDownloadRequest->Timeout(CTimeout{8000, 8000, 500, 8});
	m_pDownloadRequest->SkipByFileTime(true);
	m_pDownloadRequest->MaxResponseSize(4 * 1024 * 1024);
	if(g_Config.m_AcDownloadSpeedLimitKbps > 0)
		m_pDownloadRequest->MaxDownloadSpeed((int64_t)g_Config.m_AcDownloadSpeedLimitKbps * 1024);
	m_pDownloadRequest->IpResolve(IPRESOLVE::V4);
	m_pDownloadRequest->LogProgress(HTTPLOG::NONE);
	m_pDownloadRequest->Header("User-Agent: AClient");
	m_DownloadingSkinName = pSkinName;
	Http()->Run(m_pDownloadRequest);
}

bool CAClientGameSkins::CanDownloadEntities() const
{
	if(!g_Config.m_ClDownloadEntities)
		return false;
	if(Client()->State() != IClient::STATE_ONLINE)
		return false;

	const bool OptInitial = g_Config.m_AcGameskinDownloadInitial != 0;
	const bool OptFrozen = g_Config.m_AcGameskinDownloadFrozen != 0;

	if(!OptInitial && !OptFrozen)
		return true;

	bool InInitial = false;
	if(OptInitial && m_InitialDownloadPhase)
	{
		if(m_ServerJoinTime > 0 && (time_get() - m_ServerJoinTime) < time_freq() * 20)
			InInitial = true;
		else
			const_cast<CAClientGameSkins *>(this)->m_InitialDownloadPhase = false;
	}

	bool IsFrozen = false;
	if(OptFrozen)
	{
		IsFrozen = IsLocalPlayerFrozen();
	}

	if(OptInitial && OptFrozen)
		return InInitial || IsFrozen;
	if(OptInitial)
		return InInitial;
	if(OptFrozen)
		return IsFrozen;

	return true;
}

void CAClientGameSkins::StartEntitiesDownload(const char *pEntitiesName)
{
	if(!CanDownloadEntities())
		return;
	if(m_pDownloadRequest || m_pDownloadEntitiesRequest)
		return;
	const int64_t Now = time_get();
	if(m_LastDownloadFinishTime > 0 && (Now - m_LastDownloadFinishTime) < time_freq() / 2)
		return;
	if(!pEntitiesName || !pEntitiesName[0] || str_comp(pEntitiesName, "default") == 0)
		return;

	char aCleanName[128];
	str_copy(aCleanName, pEntitiesName);
	int NameLen = str_length(aCleanName);
	if(NameLen > 4 && str_comp_nocase(aCleanName + NameLen - 4, ".png") == 0)
	{
		aCleanName[NameLen - 4] = '\0';
	}

	if(aCleanName[0] == '\0' || str_comp(aCleanName, "default") == 0)
		return;

	if(m_sFailedEntities.find(aCleanName) != m_sFailedEntities.end())
		return;

	for(const char *p = aCleanName; *p; ++p)
	{
		if(*p == '/' || *p == '\\' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '|')
			return;
	}
	if(str_find(aCleanName, ".."))
		return;

	Storage()->CreateFolder("downloaded_entities", IStorage::TYPE_SAVE);

	char aEscaped[128];
	EscapeUrl(aEscaped, sizeof(aEscaped), aCleanName);

	char aUrl[512];
	str_format(aUrl, sizeof(aUrl), "%s%s.png", g_Config.m_ClEntitiesDownloadUrl, aEscaped);

	char aDest[128];
	str_format(aDest, sizeof(aDest), "downloaded_entities/%s.png", aCleanName);

	m_pDownloadEntitiesRequest = HttpGetFile(aUrl, Storage(), aDest, IStorage::TYPE_SAVE);
	m_pDownloadEntitiesRequest->Timeout(CTimeout{8000, 8000, 500, 8});
	m_pDownloadEntitiesRequest->SkipByFileTime(true);
	m_pDownloadEntitiesRequest->MaxResponseSize(4 * 1024 * 1024);
	if(g_Config.m_AcDownloadSpeedLimitKbps > 0)
		m_pDownloadEntitiesRequest->MaxDownloadSpeed((int64_t)g_Config.m_AcDownloadSpeedLimitKbps * 1024);
	m_pDownloadEntitiesRequest->IpResolve(IPRESOLVE::V4);
	m_pDownloadEntitiesRequest->LogProgress(HTTPLOG::NONE);
	m_pDownloadEntitiesRequest->Header("User-Agent: AClient");
	m_DownloadingEntitiesName = aCleanName;
	Http()->Run(m_pDownloadEntitiesRequest);
}

IGraphics::CTextureHandle CAClientGameSkins::GetOrLoadEntitiesTexture(const char *pName)
{
	if(!pName || !pName[0] || str_comp(pName, "default") == 0)
		return IGraphics::CTextureHandle();

	char aCleanName[128];
	str_copy(aCleanName, pName);
	int NameLen = str_length(aCleanName);
	if(NameLen > 4 && str_comp_nocase(aCleanName + NameLen - 4, ".png") == 0)
	{
		aCleanName[NameLen - 4] = '\0';
	}

	if(aCleanName[0] == '\0' || str_comp(aCleanName, "default") == 0)
		return IGraphics::CTextureHandle();

	if(IsEntitiesBlacklisted(aCleanName))
		return IGraphics::CTextureHandle();

	auto it = m_mLoadedEntitiesTextures.find(aCleanName);
	if(it != m_mLoadedEntitiesTextures.end())
		return it->second;

	if(m_sFailedEntities.find(aCleanName) != m_sFailedEntities.end())
		return IGraphics::CTextureHandle();

	if(m_sMissingOnDiskEntities.find(aCleanName) != m_sMissingOnDiskEntities.end())
	{
		if(g_Config.m_ClDownloadEntities)
			StartEntitiesDownload(aCleanName);
		return IGraphics::CTextureHandle();
	}

	char aPath[IO_MAX_PATH_LENGTH];
	bool Found = false;

	// 1. assets/entities/<name>/ddnet.png
	str_format(aPath, sizeof(aPath), "assets/entities/%s/ddnet.png", aCleanName);
	if(Storage()->FileExists(aPath, IStorage::TYPE_ALL))
		Found = true;

	// 2. assets/entities/<name>.png
	if(!Found)
	{
		str_format(aPath, sizeof(aPath), "assets/entities/%s.png", aCleanName);
		if(Storage()->FileExists(aPath, IStorage::TYPE_ALL))
			Found = true;
	}

	// 3. assets/entities/<name>/vanilla.png
	if(!Found)
	{
		str_format(aPath, sizeof(aPath), "assets/entities/%s/vanilla.png", aCleanName);
		if(Storage()->FileExists(aPath, IStorage::TYPE_ALL))
			Found = true;
	}

	// 4. downloaded_entities/<name>.png
	if(!Found)
	{
		str_format(aPath, sizeof(aPath), "downloaded_entities/%s.png", aCleanName);
		if(Storage()->FileExists(aPath, IStorage::TYPE_ALL))
			Found = true;
	}

	// 5. downloaded_entities/<name>/ddnet.png
	if(!Found)
	{
		str_format(aPath, sizeof(aPath), "downloaded_entities/%s/ddnet.png", aCleanName);
		if(Storage()->FileExists(aPath, IStorage::TYPE_ALL))
			Found = true;
	}

	if(Found)
	{
		m_LastGpuLoadTime = time_get();
		IGraphics::CTextureHandle Tex = Graphics()->LoadTexture(aPath, IStorage::TYPE_ALL);
		if(Tex.IsValid() && !Tex.IsNullTexture())
		{
			m_mLoadedEntitiesTextures[aCleanName] = Tex;
			return Tex;
		}
		else
		{
			m_sFailedEntities.insert(aCleanName);
		}
	}
	else
	{
		m_sMissingOnDiskEntities.insert(aCleanName);
		if(g_Config.m_ClDownloadEntities)
			StartEntitiesDownload(aCleanName);
	}

	return IGraphics::CTextureHandle();
}

static constexpr int GAME_SKIN_SPRITE_COUNT = 23;

static int UploadGameSkinSprites(IGraphics *pGraphics, SClientGameSkin &Skin, const CImageInfo &ImgInfo, const std::optional<CImageInfo> &FallbackInfo, int StartStep, int MaxCount)
{
	struct SSpriteSlot
	{
		IGraphics::CTextureHandle *m_pDst;
		IGraphics::CTextureHandle *m_pAlias;
		int m_SpriteId;
	};
	const SSpriteSlot aSlots[GAME_SKIN_SPRITE_COUNT] = {
		{&Skin.m_SpriteHookChain, nullptr, SPRITE_HOOK_CHAIN},
		{&Skin.m_SpriteHookHead, nullptr, SPRITE_HOOK_HEAD},
		{&Skin.m_SpriteWeaponHammer, &Skin.m_aSpriteWeapons[0], SPRITE_WEAPON_HAMMER_BODY},
		{&Skin.m_SpriteWeaponGun, &Skin.m_aSpriteWeapons[1], SPRITE_WEAPON_GUN_BODY},
		{&Skin.m_SpriteWeaponShotgun, &Skin.m_aSpriteWeapons[2], SPRITE_WEAPON_SHOTGUN_BODY},
		{&Skin.m_SpriteWeaponGrenade, &Skin.m_aSpriteWeapons[3], SPRITE_WEAPON_GRENADE_BODY},
		{&Skin.m_SpriteWeaponLaser, &Skin.m_aSpriteWeapons[4], SPRITE_WEAPON_LASER_BODY},
		{&Skin.m_SpriteWeaponNinja, &Skin.m_aSpriteWeapons[5], SPRITE_WEAPON_NINJA_BODY},
		{&Skin.m_aSpriteWeaponGunMuzzles[0], &Skin.m_aaSpriteWeaponsMuzzles[1][0], SPRITE_WEAPON_GUN_MUZZLE1},
		{&Skin.m_aSpriteWeaponGunMuzzles[1], &Skin.m_aaSpriteWeaponsMuzzles[1][1], SPRITE_WEAPON_GUN_MUZZLE2},
		{&Skin.m_aSpriteWeaponGunMuzzles[2], &Skin.m_aaSpriteWeaponsMuzzles[1][2], SPRITE_WEAPON_GUN_MUZZLE3},
		{&Skin.m_aSpriteWeaponShotgunMuzzles[0], &Skin.m_aaSpriteWeaponsMuzzles[2][0], SPRITE_WEAPON_SHOTGUN_MUZZLE1},
		{&Skin.m_aSpriteWeaponShotgunMuzzles[1], &Skin.m_aaSpriteWeaponsMuzzles[2][1], SPRITE_WEAPON_SHOTGUN_MUZZLE2},
		{&Skin.m_aSpriteWeaponShotgunMuzzles[2], &Skin.m_aaSpriteWeaponsMuzzles[2][2], SPRITE_WEAPON_SHOTGUN_MUZZLE3},
		{&Skin.m_aaSpriteWeaponNinjaMuzzles[0], &Skin.m_aaSpriteWeaponsMuzzles[5][0], SPRITE_WEAPON_NINJA_MUZZLE1},
		{&Skin.m_aaSpriteWeaponNinjaMuzzles[1], &Skin.m_aaSpriteWeaponsMuzzles[5][1], SPRITE_WEAPON_NINJA_MUZZLE2},
		{&Skin.m_aaSpriteWeaponNinjaMuzzles[2], &Skin.m_aaSpriteWeaponsMuzzles[5][2], SPRITE_WEAPON_NINJA_MUZZLE3},
		{&Skin.m_SpriteWeaponHammerCursor, &Skin.m_aSpriteWeaponCursors[0], SPRITE_WEAPON_HAMMER_CURSOR},
		{&Skin.m_SpriteWeaponGunCursor, &Skin.m_aSpriteWeaponCursors[1], SPRITE_WEAPON_GUN_CURSOR},
		{&Skin.m_SpriteWeaponShotgunCursor, &Skin.m_aSpriteWeaponCursors[2], SPRITE_WEAPON_SHOTGUN_CURSOR},
		{&Skin.m_SpriteWeaponGrenadeCursor, &Skin.m_aSpriteWeaponCursors[3], SPRITE_WEAPON_GRENADE_CURSOR},
		{&Skin.m_SpriteWeaponLaserCursor, &Skin.m_aSpriteWeaponCursors[4], SPRITE_WEAPON_LASER_CURSOR},
		{&Skin.m_SpriteWeaponNinjaCursor, &Skin.m_aSpriteWeaponCursors[5], SPRITE_WEAPON_NINJA_CURSOR},
	};

	const int EndStep = std::min(StartStep + MaxCount, GAME_SKIN_SPRITE_COUNT);
	for(int Step = StartStep; Step < EndStep; ++Step)
	{
		const SSpriteSlot &Slot = aSlots[Step];
		*Slot.m_pDst = pGraphics->LoadSpriteTexture(ImgInfo, FallbackInfo, &g_pData->m_aSprites[Slot.m_SpriteId]);
		if(Slot.m_pAlias)
			*Slot.m_pAlias = *Slot.m_pDst;
	}
	return EndStep;
}

void CAClientGameSkins::EnsureFallbackGameImage()
{
	if(m_FallbackGameImage.has_value() || !Graphics() || !g_pData)
		return;
	CImageInfo DefaultInfo;
	if(Graphics()->LoadPng(DefaultInfo, g_pData->m_aImages[IMAGE_GAME].m_pFilename, IStorage::TYPE_ALL))
		m_FallbackGameImage = std::move(DefaultInfo);
}

void CAClientGameSkins::ResetPendingGameSkinLoad(bool UnloadTextures)
{
	if(UnloadTextures && m_PendingSkinLoad.m_Active && Graphics())
		UnloadSkin(m_PendingSkinLoad.m_Skin);
	m_PendingSkinLoad.m_Skin = {};
	m_PendingSkinLoad.m_ImgInfo.Free();
	m_PendingSkinLoad.m_Name.clear();
	m_PendingSkinLoad.m_aPath[0] = '\0';
	m_PendingSkinLoad.m_Step = -1;
	m_PendingSkinLoad.m_Active = false;
}

void CAClientGameSkins::QueueGameSkinLoad(const char *pName)
{
	if(!pName || !pName[0] || str_comp(pName, "default") == 0)
		return;
	if(IsGameSkinBlacklisted(pName))
		return;
	if(m_mLoadedGameSkins.find(pName) != m_mLoadedGameSkins.end())
		return;
	if(m_sFailedSkins.find(pName) != m_sFailedSkins.end())
		return;
	if(m_mLoadedGameSkins.size() >= 16 || m_PendingSkinLoad.m_Active)
		return;

	if(m_sMissingOnDiskSkins.find(pName) != m_sMissingOnDiskSkins.end())
	{
		if(g_Config.m_ClDownloadGameskins)
			StartDownload(pName);
		return;
	}

	char aPath[IO_MAX_PATH_LENGTH];
	if(!FindGameSkinFile(pName, aPath, sizeof(aPath)))
	{
		m_sMissingOnDiskSkins.insert(pName);
		if(g_Config.m_ClDownloadGameskins)
			StartDownload(pName);
		return;
	}

	m_PendingSkinLoad.m_Active = true;
	m_PendingSkinLoad.m_Name = pName;
	str_copy(m_PendingSkinLoad.m_aPath, aPath);
	m_PendingSkinLoad.m_Skin = {};
	m_PendingSkinLoad.m_ImgInfo.Free();
	m_PendingSkinLoad.m_Step = -1;
}

bool CAClientGameSkins::StepPendingGameSkinLoad()
{
	if(!m_PendingSkinLoad.m_Active)
		return false;

	if(m_PendingSkinLoad.m_Step < 0)
	{
		EnsureFallbackGameImage();

		CImageInfo ImgInfo;
		if(!Graphics()->LoadPng(ImgInfo, m_PendingSkinLoad.m_aPath, IStorage::TYPE_ALL))
		{
			const std::string FailedName = m_PendingSkinLoad.m_Name;
			ResetPendingGameSkinLoad(false);
			m_sFailedSkins.insert(FailedName);
			return true;
		}

		if(!Graphics()->CheckImageDivisibility(m_PendingSkinLoad.m_aPath, ImgInfo, g_pData->m_aSprites[SPRITE_HOOK_HEAD].m_pSet->m_Gridx, g_pData->m_aSprites[SPRITE_HOOK_HEAD].m_pSet->m_Gridy, true) || !Graphics()->IsImageFormatRgba(m_PendingSkinLoad.m_aPath, ImgInfo))
		{
			ImgInfo.Free();
			const std::string FailedName = m_PendingSkinLoad.m_Name;
			ResetPendingGameSkinLoad(false);
			m_sFailedSkins.insert(FailedName);
			return true;
		}

		m_PendingSkinLoad.m_ImgInfo = std::move(ImgInfo);
		m_PendingSkinLoad.m_Step = 0;
		m_LastGpuLoadTime = time_get();
		return true;
	}

	// Spread GPU sprite texture uploads across multiple frames (4 sprites per frame)
	constexpr int SPRITES_PER_FRAME = 4;
	m_PendingSkinLoad.m_Step = UploadGameSkinSprites(Graphics(), m_PendingSkinLoad.m_Skin, m_PendingSkinLoad.m_ImgInfo, m_FallbackGameImage, m_PendingSkinLoad.m_Step, SPRITES_PER_FRAME);

	if(m_PendingSkinLoad.m_Step >= GAME_SKIN_SPRITE_COUNT)
	{
		const std::string CompletedName = m_PendingSkinLoad.m_Name;
		m_mLoadedGameSkins[CompletedName] = m_PendingSkinLoad.m_Skin;
		ResetPendingGameSkinLoad(false);
		m_LastGpuLoadTime = time_get();
		UpdateAllPlayerSkins();
	}
	return true;
}

const SClientGameSkin *CAClientGameSkins::GetOrLoadGameSkin(const char *pName)
{
	if(!pName || !pName[0] || str_comp(pName, "default") == 0)
		return nullptr;
	if(IsGameSkinBlacklisted(pName))
		return nullptr;

	auto it = m_mLoadedGameSkins.find(pName);
	if(it != m_mLoadedGameSkins.end())
		return &it->second;

	if(m_sFailedSkins.find(pName) != m_sFailedSkins.end())
		return nullptr;

	if(m_PendingSkinLoad.m_Active && m_PendingSkinLoad.m_Name == pName)
		ResetPendingGameSkinLoad(true);

	if(m_sMissingOnDiskSkins.find(pName) != m_sMissingOnDiskSkins.end())
	{
		if(g_Config.m_ClDownloadGameskins)
			StartDownload(pName);
		return nullptr;
	}

	char aPath[IO_MAX_PATH_LENGTH];
	if(!FindGameSkinFile(pName, aPath, sizeof(aPath)))
	{
		m_sMissingOnDiskSkins.insert(pName);
		if(g_Config.m_ClDownloadGameskins)
			StartDownload(pName);
		return nullptr;
	}

	if(m_mLoadedGameSkins.size() >= 16)
		return nullptr;

	m_LastGpuLoadTime = time_get();

	CImageInfo ImgInfo;
	if(!Graphics()->LoadPng(ImgInfo, aPath, IStorage::TYPE_ALL))
	{
		m_sFailedSkins.insert(pName);
		return nullptr;
	}

	EnsureFallbackGameImage();
	const std::optional<CImageInfo> &FallbackInfo = m_FallbackGameImage;

	if(!Graphics()->CheckImageDivisibility(aPath, ImgInfo, g_pData->m_aSprites[SPRITE_HOOK_HEAD].m_pSet->m_Gridx, g_pData->m_aSprites[SPRITE_HOOK_HEAD].m_pSet->m_Gridy, true) || !Graphics()->IsImageFormatRgba(aPath, ImgInfo))
	{
		ImgInfo.Free();
		m_sFailedSkins.insert(pName);
		return nullptr;
	}

	SClientGameSkin &Skin = m_mLoadedGameSkins[pName];
	UploadGameSkinSprites(Graphics(), Skin, ImgInfo, FallbackInfo, 0, GAME_SKIN_SPRITE_COUNT);
	ImgInfo.Free();

	return &Skin;
}

bool CAClientGameSkins::IsPlayerAClient(int ClientId) const
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return false;
	if(!GameClient()->m_aClients[ClientId].m_Active)
		return false;
	if(ClientId == GameClient()->m_aLocalIds[0])
		return true;
	if(Client()->DummyConnected() && ClientId == GameClient()->m_aLocalIds[1])
		return true;
	return GameClient()->m_aClients[ClientId].m_IsAClient;
}

const char *CAClientGameSkins::GetPlayerAClientVersion(int ClientId) const
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return nullptr;
	if(!GameClient()->m_aClients[ClientId].m_Active)
		return nullptr;
	if(ClientId == GameClient()->m_aLocalIds[0])
		return ACLIENT_VERSION;
	if(Client()->DummyConnected() && ClientId == GameClient()->m_aLocalIds[1])
		return ACLIENT_VERSION;
	if(GameClient()->m_aClients[ClientId].m_aAClientVersion[0] != '\0')
		return GameClient()->m_aClients[ClientId].m_aAClientVersion;
	return nullptr;
}

void CAClientGameSkins::SendPresenceLeave(const char *pServer, const char *pPlayer)
{
	if(!pServer || !pServer[0] || !pPlayer || !pPlayer[0])
		return;

	const int64_t Now = time_get();
	if(m_LastLeaveTime > 0 && (Now - m_LastLeaveTime) < time_freq() * 5 &&
		str_comp(m_aLastLeaveServer, pServer) == 0 &&
		str_comp(m_aLastLeavePlayer, pPlayer) == 0)
	{
		return;
	}
	m_LastLeaveTime = Now;
	str_copy(m_aLastLeaveServer, pServer);
	str_copy(m_aLastLeavePlayer, pPlayer);

	const char *pBaseUrl = (g_Config.m_AcPresenceUrl[0] != '\0' && str_find(g_Config.m_AcPresenceUrl, "workers.dev") == nullptr) ? g_Config.m_AcPresenceUrl : AClientBackend::SUPABASE_URL;

	char aEscPlayer[128];
	char aEscServer[128];
	EscapeJson(aEscPlayer, sizeof(aEscPlayer), pPlayer);
	EscapeJson(aEscServer, sizeof(aEscServer), pServer);

	char aPostUrl[512];
	str_format(aPostUrl, sizeof(aPostUrl), "%s/rest/v1/rpc/aclient_leave", pBaseUrl);

	char aPayload[512];
	str_format(aPayload, sizeof(aPayload),
		"{\"p_server\":\"%s\",\"p_player\":\"%s\"}",
		aEscServer, aEscPlayer);

	std::shared_ptr<IHttpRequest> pPost = HttpPostJson(aPostUrl, aPayload);
	AClientBackend::ConfigureSupabaseRequest(pPost, CTimeout{2000, 2000, 500, 2}, 8 * 1024);
	Http()->Run(pPost);
}

void CAClientGameSkins::RefreshPresence(bool ForceAnnounce)
{
	if(Client()->State() != IClient::STATE_ONLINE)
		return;

	char aServerAddr[128] = {0};
	net_addr_str(&Client()->ServerAddress(), aServerAddr, sizeof(aServerAddr), true);
	if(!aServerAddr[0])
		return;

	const int LocalId = GameClient()->m_aLocalIds[0];
	if(LocalId < 0 || LocalId >= MAX_CLIENTS || !GameClient()->m_aClients[LocalId].m_Active || GameClient()->m_aClients[LocalId].m_aName[0] == '\0')
		return;

	char aPrimaryPlayer[128];
	TrimPlayerName(GameClient()->m_aClients[LocalId].m_aName, aPrimaryPlayer, sizeof(aPrimaryPlayer));
	if(aPrimaryPlayer[0] == '\0')
		return;

	char aPrimaryDummy[128] = {0};
	if(Client()->DummyConnected())
	{
		const int DummyId = GameClient()->m_aLocalIds[1];
		if(DummyId >= 0 && DummyId < MAX_CLIENTS && GameClient()->m_aClients[DummyId].m_Active && GameClient()->m_aClients[DummyId].m_aName[0] != '\0')
		{
			TrimPlayerName(GameClient()->m_aClients[DummyId].m_aName, aPrimaryDummy, sizeof(aPrimaryDummy));
		}
	}

	const char *pAssetGame = (!g_Config.m_AcShowRemoteGameSkins || g_Config.m_ClAssetGame[0] == '\0') ? "default" : g_Config.m_ClAssetGame;
	const char *pAssetEntities = (g_Config.m_ClAssetsEntities[0] == '\0') ? "default" : g_Config.m_ClAssetsEntities;
	const char *pDummyAssetEntities = (g_Config.m_ClDummyAssetEntities[0] != '\0') ? g_Config.m_ClDummyAssetEntities : pAssetEntities;

	const char *pBaseUrl = (g_Config.m_AcPresenceUrl[0] != '\0' && str_find(g_Config.m_AcPresenceUrl, "workers.dev") == nullptr) ? g_Config.m_AcPresenceUrl : AClientBackend::SUPABASE_URL;

	int64_t Now = time_get();
	const bool ServerChanged = (m_aLastServerAddress[0] == '\0') || (str_comp(m_aLastServerAddress, aServerAddr) != 0);

	if(ForceAnnounce)
	{
		// If server address changed, send leave for previous server
		if(m_aLastServerAddress[0] != '\0' && str_comp(m_aLastServerAddress, aServerAddr) != 0)
		{
			if(m_aLastAnnouncedPlayer[0] != '\0')
				SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedPlayer);
			if(m_aLastAnnouncedDummy[0] != '\0')
				SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedDummy);
		}
		else if(m_aLastServerAddress[0] != '\0' && m_aLastAnnouncedPlayer[0] != '\0' && str_comp(m_aLastAnnouncedPlayer, aPrimaryPlayer) != 0)
		{
			SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedPlayer);
		}

		if(m_aLastServerAddress[0] != '\0' && m_aLastAnnouncedDummy[0] != '\0' && str_comp(m_aLastAnnouncedDummy, aPrimaryDummy) != 0)
		{
			SendPresenceLeave(m_aLastServerAddress, m_aLastAnnouncedDummy);
		}

		str_copy(m_aLastServerAddress, aServerAddr);
		str_copy(m_aLastAnnouncedPlayer, aPrimaryPlayer);
		str_copy(m_aLastAnnouncedDummy, aPrimaryDummy);
		str_copy(m_aLastAnnouncedSkin, pAssetGame);
		str_copy(m_aLastAnnouncedEntities, pAssetEntities);
		str_copy(m_aLastAnnouncedDummyEntities, pDummyAssetEntities);
		m_LastPresenceAnnounceTime = Now;

		char aEscServer[128];
		EscapeJson(aEscServer, sizeof(aEscServer), aServerAddr);

		char aPostUrl[512];
		str_format(aPostUrl, sizeof(aPostUrl), "%s/rest/v1/rpc/aclient_presence", pBaseUrl);

		auto SendPresencePost = [&](const char *pPlayerNameToAnnounce, const char *pSkinToAnnounce, const char *pEntitiesToAnnounce) {
			if(!pPlayerNameToAnnounce || !pPlayerNameToAnnounce[0])
				return;
			char aEscPlayer[128];
			EscapeJson(aEscPlayer, sizeof(aEscPlayer), pPlayerNameToAnnounce);
			char aEscSkin[128];
			EscapeJson(aEscSkin, sizeof(aEscSkin), pSkinToAnnounce);
			char aEscEntities[128];
			EscapeJson(aEscEntities, sizeof(aEscEntities), pEntitiesToAnnounce);

			char aPayload[640];
			if(m_PresencePostSupportsVersion)
			{
				char aEscVersion[64];
				EscapeJson(aEscVersion, sizeof(aEscVersion), ACLIENT_VERSION);
				str_format(aPayload, sizeof(aPayload),
					"{\"p_server\":\"%s\",\"p_player\":\"%s\",\"p_asset_game\":\"%s\",\"p_asset_entities\":\"%s\",\"p_client_version\":\"%s\"}",
					aEscServer, aEscPlayer, aEscSkin, aEscEntities, aEscVersion);
			}
			else
			{
				str_format(aPayload, sizeof(aPayload),
					"{\"p_server\":\"%s\",\"p_player\":\"%s\",\"p_asset_game\":\"%s\",\"p_asset_entities\":\"%s\"}",
					aEscServer, aEscPlayer, aEscSkin, aEscEntities);
			}

			std::shared_ptr<IHttpRequest> pPost = HttpPostJson(aPostUrl, aPayload);
			AClientBackend::ConfigureSupabaseRequest(pPost, CTimeout{3000, 3000, 500, 3}, 16 * 1024);
			Http()->Run(pPost);
			if(m_PresencePostSupportsVersion && (!m_pPresencePostRequest || m_pPresencePostRequest->Done()))
				m_pPresencePostRequest = pPost;
		};

		// 1. Announce player
		SendPresencePost(aPrimaryPlayer, pAssetGame, pAssetEntities);

		// 1b. Announce dummy if connected
		if(aPrimaryDummy[0] != '\0' && str_comp(aPrimaryDummy, aPrimaryPlayer) != 0)
			SendPresencePost(aPrimaryDummy, pAssetGame, pDummyAssetEntities);
		m_LastPresencePostTime = Now;
	}

	// Avoid redundant GET when only announcing own skin/entities change on the same server
	if(ForceAnnounce && !ServerChanged && m_LastPresenceRefreshTime > 0 && (Now - m_LastPresenceRefreshTime) < time_freq() * 15)
	{
		return;
	}

	// 2. Fetch remote gameskins and AClient presence via GET
	if(!ForceAnnounce && m_pPresenceRequest && !m_pPresenceRequest->Done())
	{
		// A poll GET is already in-flight, avoid restarting it prematurely
		return;
	}

	if(m_pPresenceRequest && !m_pPresenceRequest->Done())
	{
		m_pPresenceRequest->Abort();
	}

	m_LastPresenceRefreshTime = Now;

	const bool WantRemoteAssets = (g_Config.m_AcShowRemoteGameSkins != 0) || (g_Config.m_AcShowRemoteEntitiesOnHook != 0);
	if(!WantRemoteAssets && (!m_mRemotePlayerGameSkins.empty() || !m_mRemotePlayerEntities.empty()))
	{
		m_mRemotePlayerGameSkins.clear();
		m_mRemotePlayerEntities.clear();
		UpdateAllPlayerSkins();
	}

	char aEscapedServer[256];
	EscapeUrl(aEscapedServer, sizeof(aEscapedServer), aServerAddr);

	int64_t NowEpochMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	int64_t MinUpdatedAt = NowEpochMs - 3600000; // 1 hora

	// Always query AClient presence so Tab badges & Music Share work even with remote gameskins/entities disabled.
	// When remote assets are disabled, request only player + client_version + updated_at to minimize payload size.
	const char *pSelectCols = m_PresenceSelectSupportsVersion ?
					  (WantRemoteAssets ? "player,asset_game,asset_entities,client_version,updated_at" : "player,client_version,updated_at") :
					  (WantRemoteAssets ? "player,asset_game,asset_entities,updated_at" : "player,updated_at");
	char aGetUrl[512];
	str_format(aGetUrl, sizeof(aGetUrl), "%s/rest/v1/presence?server=eq.%s&updated_at=gt.%" PRId64 "&select=%s&order=updated_at.desc&limit=64", pBaseUrl, aEscapedServer, MinUpdatedAt, pSelectCols);

	m_pPresenceRequest = HttpGet(aGetUrl);
	AClientBackend::ConfigureSupabaseRequest(m_pPresenceRequest, CTimeout{4000, 4000, 500, 4}, 128 * 1024);
	Http()->Run(m_pPresenceRequest);
}

void CAClientGameSkins::UpdateAllPlayerSkins()
{
	const int LocalClientId = GameClient()->m_Snap.m_LocalClientId;
	const int DummyClientId = Client()->DummyConnected() ? GameClient()->m_aLocalIds[1] : -1;

	for(int i = 0; i < MAX_CLIENTS; ++i)
	{
		if(!GameClient()->m_aClients[i].m_Active)
			continue;

		// Manual overrides (set_player_entities) survive presence refreshes
		const char *pManualEnt = nullptr;
		{
			auto itManual = m_mManualEntities.find(GameClient()->m_aClients[i].m_aName);
			if(itManual != m_mManualEntities.end())
				pManualEnt = itManual->second.c_str();
		}

		if(i == LocalClientId)
		{
			// Local entities are already rendered by the map; never assign m_CustomEntitiesTexture
			// on the local player (remote-entities-on-hook is strictly for other players).
			GameClient()->m_aClients[i].m_aCustomEntitiesName[0] = '\0';
			GameClient()->m_aClients[i].m_CustomEntitiesTexture = IGraphics::CTextureHandle();
			str_copy(GameClient()->m_aClients[i].m_aAClientVersion, ACLIENT_VERSION);
			continue;
		}

		bool IsAClient = false;
		if(m_sRemoteAClientPlayers.find(GameClient()->m_aClients[i].m_aName) != m_sRemoteAClientPlayers.end())
			IsAClient = true;
		else
		{
			char aTrimmedPl[MAX_NAME_LENGTH];
			TrimPlayerName(GameClient()->m_aClients[i].m_aName, aTrimmedPl, sizeof(aTrimmedPl));
			if(aTrimmedPl[0] != '\0' && m_sRemoteAClientPlayers.find(aTrimmedPl) != m_sRemoteAClientPlayers.end())
				IsAClient = true;
		}
		GameClient()->m_aClients[i].m_IsAClient = IsAClient;

		if(i == DummyClientId)
		{
			str_copy(GameClient()->m_aClients[i].m_aAClientVersion, ACLIENT_VERSION);
		}
		else
		{
			auto itVer = m_mRemotePlayerVersions.find(GameClient()->m_aClients[i].m_aName);
			if(itVer == m_mRemotePlayerVersions.end())
			{
				char aTrimmedVer[MAX_NAME_LENGTH];
				TrimPlayerName(GameClient()->m_aClients[i].m_aName, aTrimmedVer, sizeof(aTrimmedVer));
				if(aTrimmedVer[0] != '\0')
					itVer = m_mRemotePlayerVersions.find(aTrimmedVer);
			}
			if(itVer != m_mRemotePlayerVersions.end() && !itVer->second.empty())
				str_copy(GameClient()->m_aClients[i].m_aAClientVersion, itVer->second.c_str());
			else
				GameClient()->m_aClients[i].m_aAClientVersion[0] = '\0';
		}

		auto it = m_mRemotePlayerGameSkins.find(GameClient()->m_aClients[i].m_aName);
		if(it == m_mRemotePlayerGameSkins.end())
		{
			char aTrimmed[MAX_NAME_LENGTH];
			TrimPlayerName(GameClient()->m_aClients[i].m_aName, aTrimmed, sizeof(aTrimmed));
			if(aTrimmed[0] != '\0')
				it = m_mRemotePlayerGameSkins.find(aTrimmed);
		}
		if(it != m_mRemotePlayerGameSkins.end() && !it->second.empty() && str_comp(it->second.c_str(), "default") != 0)
		{
			str_copy(GameClient()->m_aClients[i].m_aCustomGameSkinName, it->second.c_str());
			if(IsGameSkinBlacklisted(it->second.c_str()))
			{
				GameClient()->m_aClients[i].m_pCustomGameSkin = nullptr;
			}
			else
			{
				auto itLoaded = m_mLoadedGameSkins.find(it->second);
				GameClient()->m_aClients[i].m_pCustomGameSkin = (itLoaded != m_mLoadedGameSkins.end()) ? &itLoaded->second : nullptr;
			}
		}
		else
		{
			GameClient()->m_aClients[i].m_pCustomGameSkin = nullptr;
			GameClient()->m_aClients[i].m_aCustomGameSkinName[0] = '\0';
		}

		const char *pEntitiesToLoad = nullptr;
		if(pManualEnt)
		{
			pEntitiesToLoad = pManualEnt;
		}
		else if(i == DummyClientId && g_Config.m_ClDummyAssetEntities[0] != '\0')
		{
			pEntitiesToLoad = g_Config.m_ClDummyAssetEntities;
		}
		else
		{
			auto itEnt = m_mRemotePlayerEntities.find(GameClient()->m_aClients[i].m_aName);
			if(itEnt == m_mRemotePlayerEntities.end())
			{
				char aTrimmedEnt[MAX_NAME_LENGTH];
				TrimPlayerName(GameClient()->m_aClients[i].m_aName, aTrimmedEnt, sizeof(aTrimmedEnt));
				if(aTrimmedEnt[0] != '\0')
					itEnt = m_mRemotePlayerEntities.find(aTrimmedEnt);
			}
			if(itEnt != m_mRemotePlayerEntities.end() && !itEnt->second.empty() && str_comp(itEnt->second.c_str(), "default") != 0)
			{
				pEntitiesToLoad = itEnt->second.c_str();
			}
		}

		if(pEntitiesToLoad && pEntitiesToLoad[0] != '\0' && str_comp(pEntitiesToLoad, "default") != 0)
		{
			str_copy(GameClient()->m_aClients[i].m_aCustomEntitiesName, pEntitiesToLoad);
			if(g_Config.m_AcShowRemoteEntitiesOnHook && !IsEntitiesBlacklisted(pEntitiesToLoad))
			{
				char aCleanEnt[128];
				str_copy(aCleanEnt, pEntitiesToLoad);
				int EntLen = str_length(aCleanEnt);
				if(EntLen > 4 && str_comp_nocase(aCleanEnt + EntLen - 4, ".png") == 0)
					aCleanEnt[EntLen - 4] = '\0';
				auto itLoadedEnt = m_mLoadedEntitiesTextures.find(aCleanEnt);
				GameClient()->m_aClients[i].m_CustomEntitiesTexture = (itLoadedEnt != m_mLoadedEntitiesTextures.end()) ? itLoadedEnt->second : IGraphics::CTextureHandle();
			}
			else
			{
				GameClient()->m_aClients[i].m_CustomEntitiesTexture = IGraphics::CTextureHandle();
			}
		}
		else
		{
			GameClient()->m_aClients[i].m_aCustomEntitiesName[0] = '\0';
			GameClient()->m_aClients[i].m_CustomEntitiesTexture = IGraphics::CTextureHandle();
		}
	}

	UpdateActiveSkinUsers();
	++m_AssetsScanVersion;

	if(GameClient())
	{
		GameClient()->m_Menus.InvalidateAssetsTab(ASSETS_TAB_GAME);
		GameClient()->m_Menus.InvalidateAssetsTab(ASSETS_TAB_DOWNLOADED_GAME);
	}
}

void CAClientGameSkins::OnRender()
{
	if(Client()->State() != IClient::STATE_ONLINE && g_Config.m_AcShowRemoteGameSkins && !m_FallbackGameImage.has_value())
		EnsureFallbackGameImage();

	if(Client()->State() == IClient::STATE_ONLINE && m_PendingSkinLoad.m_Active)
		StepPendingGameSkinLoad();

	static int s_LastShowRemoteEntitiesOnHook = g_Config.m_AcShowRemoteEntitiesOnHook;
	if(s_LastShowRemoteEntitiesOnHook != g_Config.m_AcShowRemoteEntitiesOnHook)
	{
		const bool EnabledNow = (g_Config.m_AcShowRemoteEntitiesOnHook != 0);
		s_LastShowRemoteEntitiesOnHook = g_Config.m_AcShowRemoteEntitiesOnHook;
		UpdateAllPlayerSkins();
		if(EnabledNow && Client()->State() == IClient::STATE_ONLINE)
		{
			m_LastPresencePayload.clear();
			RefreshPresence(false);
		}
	}
	if(m_LastShowRemoteGameSkins != g_Config.m_AcShowRemoteGameSkins ||
		m_LastDownloadGameskinsCfg != g_Config.m_ClDownloadGameskins ||
		m_LastDownloadEntitiesCfg != g_Config.m_ClDownloadEntities)
	{
		const bool GameSkinsEnabledNow = (m_LastShowRemoteGameSkins == 0 && g_Config.m_AcShowRemoteGameSkins != 0);
		m_LastShowRemoteGameSkins = g_Config.m_AcShowRemoteGameSkins;
		m_LastDownloadGameskinsCfg = g_Config.m_ClDownloadGameskins;
		m_LastDownloadEntitiesCfg = g_Config.m_ClDownloadEntities;
		++m_AssetsScanVersion;
		if(GameSkinsEnabledNow && Client()->State() == IClient::STATE_ONLINE)
		{
			m_LastPresencePayload.clear();
			RefreshPresence(false);
		}
	}

	if(m_PendingAnnounce && Client()->State() == IClient::STATE_ONLINE)
	{
		const int LocalId = GameClient()->m_aLocalIds[0];
		char aServerAddr[128] = {0};
		net_addr_str(&Client()->ServerAddress(), aServerAddr, sizeof(aServerAddr), true);
		if(aServerAddr[0] != '\0' && LocalId >= 0 && LocalId < MAX_CLIENTS && GameClient()->m_aClients[LocalId].m_Active && GameClient()->m_aClients[LocalId].m_aName[0] != '\0')
		{
			m_PendingAnnounce = false;
			RefreshPresence();
		}
	}
	else if(Client()->State() == IClient::STATE_ONLINE)
	{
		static int64_t s_LastPresenceCheckTime = 0;
		static int s_LastActiveCount = 0;
		const int64_t NowCheck = time_get();
		if(m_LastPresenceRefreshTime == 0)
			s_LastActiveCount = 0;
		if(NowCheck - s_LastPresenceCheckTime >= time_freq())
		{
			s_LastPresenceCheckTime = NowCheck;
			const int LocalId = GameClient()->m_aLocalIds[0];
			if(LocalId >= 0 && LocalId < MAX_CLIENTS && GameClient()->m_aClients[LocalId].m_Active && GameClient()->m_aClients[LocalId].m_aName[0] != '\0')
			{
				char aCurrentPlayer[128];
				TrimPlayerName(GameClient()->m_aClients[LocalId].m_aName, aCurrentPlayer, sizeof(aCurrentPlayer));

				char aCurrentDummy[128] = {0};
				if(Client()->DummyConnected())
				{
					const int DummyId = GameClient()->m_aLocalIds[1];
					if(DummyId >= 0 && DummyId < MAX_CLIENTS && GameClient()->m_aClients[DummyId].m_Active && GameClient()->m_aClients[DummyId].m_aName[0] != '\0')
					{
						TrimPlayerName(GameClient()->m_aClients[DummyId].m_aName, aCurrentDummy, sizeof(aCurrentDummy));
					}
				}

				const char *pEffectiveSkin = (!g_Config.m_AcShowRemoteGameSkins || g_Config.m_ClAssetGame[0] == '\0') ? "default" : g_Config.m_ClAssetGame;
				const char *pEffectiveEntities = (g_Config.m_ClAssetsEntities[0] == '\0') ? "default" : g_Config.m_ClAssetsEntities;
				const char *pEffectiveDummyEntities = (g_Config.m_ClDummyAssetEntities[0] != '\0') ? g_Config.m_ClDummyAssetEntities : pEffectiveEntities;
				bool SkinChanged = str_comp(m_aLastAnnouncedSkin, pEffectiveSkin) != 0;
				bool EntitiesChanged = str_comp(m_aLastAnnouncedEntities, pEffectiveEntities) != 0;
				bool DummyEntitiesChanged = str_comp(m_aLastAnnouncedDummyEntities, pEffectiveDummyEntities) != 0;
				bool NameChanged = aCurrentPlayer[0] != '\0' && str_comp(m_aLastAnnouncedPlayer, aCurrentPlayer) != 0;
				bool DummyChanged = str_comp(m_aLastAnnouncedDummy, aCurrentDummy) != 0;
				bool HeartbeatNeeded = (m_LastPresenceAnnounceTime > 0) && ((NowCheck - m_LastPresenceAnnounceTime) > time_freq() * 2700);

				bool ForceAnnounce = SkinChanged || EntitiesChanged || DummyEntitiesChanged || NameChanged || DummyChanged || HeartbeatNeeded;
				bool PeriodicRefresh = (m_LastPresenceRefreshTime == 0) || ((NowCheck - m_LastPresenceRefreshTime) > time_freq() * 90);

				bool RosterChanged = false;
				if((NowCheck - m_LastPresenceRefreshTime) > time_freq() * 30)
				{
					int RosterSignature = 0;
					int ActiveCount = 0;
					for(int i = 0; i < MAX_CLIENTS; ++i)
					{
						if(GameClient()->m_aClients[i].m_Active && GameClient()->m_aClients[i].m_aName[0] != '\0')
						{
							RosterSignature = RosterSignature * 31 + (int)str_quickhash(GameClient()->m_aClients[i].m_aName);
							++ActiveCount;
						}
					}
					if(RosterSignature != m_LastActivePlayerCount)
					{
						m_LastActivePlayerCount = RosterSignature;
						if(ActiveCount > s_LastActiveCount)
							RosterChanged = true;
					}
					s_LastActiveCount = ActiveCount;
				}

				if(ForceAnnounce)
				{
					if(m_LastPresencePostTime == 0 || (NowCheck - m_LastPresencePostTime) >= time_freq() * 2)
						RefreshPresence(true);
				}
				else if(PeriodicRefresh || RosterChanged)
				{
					RefreshPresence(false);
				}
			}
		}
	}

	if(m_pPresencePostRequest && m_pPresencePostRequest->Done())
	{
		if(m_pPresencePostRequest->State() == EHttpState::DONE && m_PresencePostSupportsVersion)
		{
			const int PostStatus = m_pPresencePostRequest->StatusCode();
			if(PostStatus == 400 || PostStatus == 404)
			{
				m_PresencePostSupportsVersion = false;
				m_pPresencePostRequest = nullptr;
				m_LastPresencePostTime = 0;
				RefreshPresence(true);
			}
		}
		if(m_pPresencePostRequest && m_pPresencePostRequest->Done())
			m_pPresencePostRequest = nullptr;
	}

	if(m_pPresenceRequest && m_pPresenceRequest->Done())
	{
		if(m_pPresenceRequest->State() == EHttpState::DONE && m_pPresenceRequest->StatusCode() == 400 && m_PresenceSelectSupportsVersion)
		{
			m_PresenceSelectSupportsVersion = false;
			m_pPresenceRequest = nullptr;
			m_LastPresenceRefreshTime = 0;
			RefreshPresence(false);
		}
		else if(m_pPresenceRequest->State() == EHttpState::DONE && m_pPresenceRequest->StatusCode() == 200)
		{
			unsigned char *pRaw = nullptr;
			size_t RawLen = 0;
			m_pPresenceRequest->Result(&pRaw, &RawLen);
			const bool PayloadUnchanged = (pRaw && RawLen > 0 && m_LastPresencePayload.size() == RawLen && m_LastPresencePayload.compare(0, RawLen, reinterpret_cast<const char *>(pRaw), RawLen) == 0);
			if(!PayloadUnchanged)
			{
				if(pRaw && RawLen > 0)
					m_LastPresencePayload.assign(reinterpret_cast<const char *>(pRaw), RawLen);
				json_value *pJson = m_pPresenceRequest->ResultJson();
			if(pJson)
			{
				const json_value *pArr = nullptr;
				if(pJson->type == json_array)
					pArr = pJson;
				else if(pJson->type == json_object)
				{
					pArr = json_object_get(pJson, "players");
					if(pArr && pArr->type != json_array)
						pArr = nullptr;
				}

				if(pArr)
				{
					TStringMap<std::string> NewSkins;
					TStringMap<std::string> NewEntities;
					TStringMap<std::string> NewVersions;
					TStringSet NewAClientPlayers;
					int64_t NowEpochMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
					int64_t MinUpdatedAt = NowEpochMs - 3600000; // 1 hora
					int Len = json_array_length(pArr);
					for(int i = 0; i < Len; ++i)
					{
						const json_value *pItem = json_array_get(pArr, i);
						if(!pItem || pItem->type != json_object)
							continue;
						const json_value *pUp = json_object_get(pItem, "updated_at");
						if(pUp && (pUp->type == json_integer || pUp->type == json_double))
						{
							int64_t UpdatedAt = (pUp->type == json_integer) ? (int64_t)pUp->u.integer : (int64_t)pUp->u.dbl;
							if(UpdatedAt < MinUpdatedAt)
								continue;
						}
						const json_value *pPl = json_object_get(pItem, "player");
						const json_value *pAs = json_object_get(pItem, "asset_game");
						const json_value *pEnt = json_object_get(pItem, "asset_entities");
						const json_value *pVer = json_object_get(pItem, "client_version");
						if(!pVer || pVer->type != json_string)
							pVer = json_object_get(pItem, "version");
						if(pPl && pPl->type == json_string)
						{
							const char *pPlName = json_string_get(pPl);
							if(pPlName && pPlName[0])
							{
								char aTrimmedPl[128];
								TrimPlayerName(pPlName, aTrimmedPl, sizeof(aTrimmedPl));
								NewAClientPlayers.insert(pPlName);
								if(aTrimmedPl[0] != '\0')
									NewAClientPlayers.insert(aTrimmedPl);

								if(pAs && pAs->type == json_string)
								{
									const char *pSkinName = json_string_get(pAs);
									if(pSkinName && pSkinName[0])
									{
										NewSkins[pPlName] = pSkinName;
										if(aTrimmedPl[0] != '\0')
											NewSkins[aTrimmedPl] = pSkinName;
									}
								}
								if(pEnt && pEnt->type == json_string)
								{
									const char *pEntName = json_string_get(pEnt);
									if(pEntName && pEntName[0])
									{
										NewEntities[pPlName] = pEntName;
										if(aTrimmedPl[0] != '\0')
											NewEntities[aTrimmedPl] = pEntName;
									}
								}
								if(pVer && pVer->type == json_string)
								{
									char aCleanVer[32];
									TrimPlayerName(json_string_get(pVer), aCleanVer, sizeof(aCleanVer));
									if(aCleanVer[0] != '\0')
									{
										NewVersions[pPlName] = aCleanVer;
										if(aTrimmedPl[0] != '\0')
											NewVersions[aTrimmedPl] = aCleanVer;
									}
								}
							}
						}
					}
					bool Changed = (m_mRemotePlayerGameSkins != NewSkins ||
							m_mRemotePlayerEntities != NewEntities ||
							m_mRemotePlayerVersions != NewVersions ||
							m_sRemoteAClientPlayers != NewAClientPlayers);
					if(Changed)
					{
						m_sRemoteAClientPlayers = std::move(NewAClientPlayers);
						m_mRemotePlayerGameSkins = std::move(NewSkins);
						m_mRemotePlayerEntities = std::move(NewEntities);
						m_mRemotePlayerVersions = std::move(NewVersions);
						UpdateAllPlayerSkins();
					}
				}
				json_value_free(pJson);
			}
			}
		}
		if(m_pPresenceRequest && m_pPresenceRequest->Done())
			m_pPresenceRequest = nullptr;
	}

	if(m_pDownloadRequest && m_pDownloadRequest->Done())
	{
		if(m_pDownloadRequest->State() == EHttpState::DONE && m_pDownloadRequest->StatusCode() == 200)
		{
			if(!m_DownloadingSkinName.empty())
			{
				m_sMissingOnDiskSkins.erase(m_DownloadingSkinName);
				if(g_Config.m_AcGameskinDownloadEcho && GameClient())
				{
					char aBuf[256];
					str_format(aBuf, sizeof(aBuf), "[AClient] Gameskin '%s' descargado.", m_DownloadingSkinName.c_str());
					GameClient()->m_Chat.Echo(aBuf);
				}
				m_LastRenderCheckTime = 0;
			}
		}
		else
		{
			if(!m_DownloadingSkinName.empty())
			{
				const int StatusCode = m_pDownloadRequest->StatusCode();
				if(g_Config.m_AcGameskinDownloadEcho && GameClient())
				{
					char aBuf[256];
					if(StatusCode == 404)
						str_format(aBuf, sizeof(aBuf), "[AClient] Gameskin '%s' no esta en la base de datos.", m_DownloadingSkinName.c_str());
					else
						str_format(aBuf, sizeof(aBuf), "[AClient] Error al descargar gameskin '%s'.", m_DownloadingSkinName.c_str());
					GameClient()->m_Chat.Echo(aBuf);
				}
				m_sFailedSkins.insert(m_DownloadingSkinName);
			}
		}
		m_LastDownloadFinishTime = time_get();
		m_pDownloadRequest = nullptr;
		m_DownloadingSkinName.clear();
		++m_AssetsScanVersion;
	}

	if(m_pDownloadEntitiesRequest && m_pDownloadEntitiesRequest->Done())
	{
		if(m_pDownloadEntitiesRequest->State() == EHttpState::DONE && m_pDownloadEntitiesRequest->StatusCode() == 200)
		{
			if(!m_DownloadingEntitiesName.empty())
			{
				m_sMissingOnDiskEntities.erase(m_DownloadingEntitiesName);
				if(g_Config.m_AcGameskinDownloadEcho && GameClient())
				{
					char aBuf[256];
					str_format(aBuf, sizeof(aBuf), "[AClient] Entities '%s' descargadas.", m_DownloadingEntitiesName.c_str());
					GameClient()->m_Chat.Echo(aBuf);
				}
				m_LastRenderCheckTime = 0;
			}
		}
		else
		{
			if(!m_DownloadingEntitiesName.empty())
			{
				const int StatusCode = m_pDownloadEntitiesRequest->StatusCode();
				if(g_Config.m_AcGameskinDownloadEcho && GameClient())
				{
					char aBuf[256];
					if(StatusCode == 404)
						str_format(aBuf, sizeof(aBuf), "[AClient] Entities '%s' no esta en la base de datos.", m_DownloadingEntitiesName.c_str());
					else
						str_format(aBuf, sizeof(aBuf), "[AClient] Error al descargar entities '%s'.", m_DownloadingEntitiesName.c_str());
					GameClient()->m_Chat.Echo(aBuf);
				}
				m_sFailedEntities.insert(m_DownloadingEntitiesName);
			}
		}
		m_LastDownloadFinishTime = time_get();
		m_pDownloadEntitiesRequest = nullptr;
		m_DownloadingEntitiesName.clear();
		++m_AssetsScanVersion;
	}

	bool CurrentlyFrozen = IsLocalPlayerFrozen();
	bool JustGotFrozen = CurrentlyFrozen && !m_WasFrozen;
	m_WasFrozen = CurrentlyFrozen;
	if(JustGotFrozen && (m_pDownloadRequest == nullptr || m_pDownloadEntitiesRequest == nullptr))
	{
		m_LastRenderCheckTime = 0;
		++m_AssetsScanVersion;
	}

	int64_t Now = time_get();
	const bool NeedRenderAssetScan = g_Config.m_AcShowRemoteGameSkins || g_Config.m_AcShowRemoteEntitiesOnHook || !m_sRemoteAClientPlayers.empty();
	if(NeedRenderAssetScan && Client()->State() == IClient::STATE_ONLINE && (Now - m_LastRenderCheckTime) > time_freq() / 2)
	{
		m_LastRenderCheckTime = Now;
		bool PerformedHeavyLoad = false;
		const bool CanLoadHeavyGpu = (m_LastGpuLoadTime == 0) || ((Now - m_LastGpuLoadTime) >= time_freq());

		for(int i = 0; i < MAX_CLIENTS; ++i)
		{
			if(!GameClient()->m_aClients[i].m_Active || i == GameClient()->m_Snap.m_LocalClientId)
				continue;

			const char *pPlName = GameClient()->m_aClients[i].m_aName;
			const unsigned NameHash = str_quickhash(pPlName);
			if(m_aSlotScanVersion[i] == m_AssetsScanVersion && m_aSlotScanNameHash[i] == NameHash)
				continue;

			bool SlotNeedsRetry = false;

			if(!GameClient()->m_aClients[i].m_IsAClient && !m_sRemoteAClientPlayers.empty())
			{
				if(m_sRemoteAClientPlayers.find(pPlName) != m_sRemoteAClientPlayers.end())
				{
					GameClient()->m_aClients[i].m_IsAClient = true;
				}
				else
				{
					char aTrimmedPl[MAX_NAME_LENGTH];
					TrimPlayerName(pPlName, aTrimmedPl, sizeof(aTrimmedPl));
					if(aTrimmedPl[0] != '\0' && m_sRemoteAClientPlayers.find(aTrimmedPl) != m_sRemoteAClientPlayers.end())
						GameClient()->m_aClients[i].m_IsAClient = true;
				}
			}
			if(GameClient()->m_aClients[i].m_IsAClient && GameClient()->m_aClients[i].m_aAClientVersion[0] == '\0' && !m_mRemotePlayerVersions.empty())
			{
				auto itVer = m_mRemotePlayerVersions.find(pPlName);
				if(itVer == m_mRemotePlayerVersions.end())
				{
					char aTrimmedPl[MAX_NAME_LENGTH];
					TrimPlayerName(pPlName, aTrimmedPl, sizeof(aTrimmedPl));
					if(aTrimmedPl[0] != '\0')
						itVer = m_mRemotePlayerVersions.find(aTrimmedPl);
				}
				if(itVer != m_mRemotePlayerVersions.end() && !itVer->second.empty())
					str_copy(GameClient()->m_aClients[i].m_aAClientVersion, itVer->second.c_str());
			}

			if(g_Config.m_AcShowRemoteGameSkins && GameClient()->m_aClients[i].m_pCustomGameSkin == nullptr)
			{
				const char *pWantedSkin = GameClient()->m_aClients[i].m_aCustomGameSkinName;
				if(pWantedSkin[0] == '\0')
				{
					auto it = m_mRemotePlayerGameSkins.find(pPlName);
					if(it == m_mRemotePlayerGameSkins.end())
					{
						char aTrimmed[MAX_NAME_LENGTH];
						TrimPlayerName(pPlName, aTrimmed, sizeof(aTrimmed));
						if(aTrimmed[0] != '\0')
							it = m_mRemotePlayerGameSkins.find(aTrimmed);
					}
					if(it != m_mRemotePlayerGameSkins.end() && !it->second.empty() && str_comp(it->second.c_str(), "default") != 0)
					{
						str_copy(GameClient()->m_aClients[i].m_aCustomGameSkinName, it->second.c_str());
						pWantedSkin = GameClient()->m_aClients[i].m_aCustomGameSkinName;
					}
				}

				if(pWantedSkin[0] != '\0' && str_comp(pWantedSkin, "default") != 0 &&
					!IsGameSkinBlacklisted(pWantedSkin) &&
					m_sFailedSkins.find(pWantedSkin) == m_sFailedSkins.end())
				{
					auto itLoaded = m_mLoadedGameSkins.find(pWantedSkin);
					if(itLoaded != m_mLoadedGameSkins.end())
					{
						GameClient()->m_aClients[i].m_pCustomGameSkin = &itLoaded->second;
					}
					else if(m_sMissingOnDiskSkins.find(pWantedSkin) != m_sMissingOnDiskSkins.end())
					{
						if(g_Config.m_ClDownloadGameskins)
						{
							StartDownload(pWantedSkin);
							SlotNeedsRetry = true;
						}
					}
					else if(!PerformedHeavyLoad && CanLoadHeavyGpu && !m_PendingSkinLoad.m_Active)
					{
						PerformedHeavyLoad = true;
						QueueGameSkinLoad(pWantedSkin);
						SlotNeedsRetry = true;
					}
					else
					{
						SlotNeedsRetry = true;
					}
				}
			}

			if(g_Config.m_AcShowRemoteEntitiesOnHook && GameClient()->m_aClients[i].m_aCustomEntitiesName[0] != '\0' && !GameClient()->m_aClients[i].m_CustomEntitiesTexture.IsValid())
			{
				const char *pWantedEnt = GameClient()->m_aClients[i].m_aCustomEntitiesName;
				if(!IsEntitiesBlacklisted(pWantedEnt) &&
					m_sFailedEntities.find(pWantedEnt) == m_sFailedEntities.end())
				{
					auto itLoadedEnt = m_mLoadedEntitiesTextures.find(pWantedEnt);
					if(itLoadedEnt != m_mLoadedEntitiesTextures.end())
					{
						GameClient()->m_aClients[i].m_CustomEntitiesTexture = itLoadedEnt->second;
					}
					else if(m_sMissingOnDiskEntities.find(pWantedEnt) != m_sMissingOnDiskEntities.end())
					{
						if(g_Config.m_ClDownloadEntities)
						{
							StartEntitiesDownload(pWantedEnt);
							SlotNeedsRetry = true;
						}
					}
					else if(!PerformedHeavyLoad && CanLoadHeavyGpu)
					{
						PerformedHeavyLoad = true;
						GameClient()->m_aClients[i].m_CustomEntitiesTexture = GetOrLoadEntitiesTexture(pWantedEnt);
						if(!GameClient()->m_aClients[i].m_CustomEntitiesTexture.IsValid())
							SlotNeedsRetry = true;
					}
					else
					{
						SlotNeedsRetry = true;
					}
				}
			}

			if(!SlotNeedsRetry)
			{
				m_aSlotScanVersion[i] = m_AssetsScanVersion;
				m_aSlotScanNameHash[i] = NameHash;
			}
		}
	}
}

void CAClientGameSkins::TriggerManualReload()
{
	m_sFailedSkins.clear();
	m_sFailedEntities.clear();
	m_sMissingOnDiskSkins.clear();
	m_sMissingOnDiskEntities.clear();
	m_ServerJoinTime = time_get();
	m_InitialDownloadPhase = true;
	++m_AssetsScanVersion;
	RefreshPresence();
}

void CAClientGameSkins::ConReloadRemoteGameSkins(IConsole::IResult *pResult, void *pUserData)
{
	CAClientGameSkins *pSelf = (CAClientGameSkins *)pUserData;
	pSelf->TriggerManualReload();
	pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", "Consultando gameskins y entities remotos...");
	return;
}

void CAClientGameSkins::ConReloadRemoteEntities(IConsole::IResult *pResult, void *pUserData)
{
	CAClientGameSkins *pSelf = (CAClientGameSkins *)pUserData;
	pSelf->TriggerManualReload();
	pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", "Consultando entities y gameskins remotos...");
	return;
}

void CAClientGameSkins::ConSetPlayerGameSkin(IConsole::IResult *pResult, void *pUserData)
{
	CAClientGameSkins *pSelf = (CAClientGameSkins *)pUserData;
	int ClientId = pResult->GetInteger(0);
	const char *pSkinName = pResult->GetString(1);
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
	{
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", "ClientId fuera de rango");
		return;
	}
	const SClientGameSkin *pSkin = pSelf->GetOrLoadGameSkin(pSkinName);
	pSelf->GameClient()->m_aClients[ClientId].m_pCustomGameSkin = pSkin;
	str_copy(pSelf->GameClient()->m_aClients[ClientId].m_aCustomGameSkinName, pSkinName);
	char aBuf[128];
	str_format(aBuf, sizeof(aBuf), "Asignado gameskin '%s' a cliente %d (cargado: %s)", pSkinName, ClientId, pSkin ? "si" : "no (fallback default)");
	pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", aBuf);
}

void CAClientGameSkins::ConSetPlayerEntities(IConsole::IResult *pResult, void *pUserData)
{
	CAClientGameSkins *pSelf = (CAClientGameSkins *)pUserData;
	int ClientId = pResult->GetInteger(0);
	const char *pEntitiesName = pResult->GetString(1);
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
	{
		pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", "ClientId fuera de rango");
		return;
	}
	IGraphics::CTextureHandle Tex = pSelf->GetOrLoadEntitiesTexture(pEntitiesName);
	pSelf->GameClient()->m_aClients[ClientId].m_CustomEntitiesTexture = Tex;
	str_copy(pSelf->GameClient()->m_aClients[ClientId].m_aCustomEntitiesName, pEntitiesName);
	pSelf->m_mManualEntities[pSelf->GameClient()->m_aClients[ClientId].m_aName] = pEntitiesName;
	char aBuf[128];
	str_format(aBuf, sizeof(aBuf), "Asignadas entities '%s' a cliente %d (cargado: %s)", pEntitiesName, ClientId, Tex.IsValid() ? "si" : "no / descargando");
	pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", aBuf);
}


void CAClientGameSkins::ConBlacklistGameSkin(IConsole::IResult *pResult, void *pUserData)
{
	CAClientGameSkins *pSelf = (CAClientGameSkins *)pUserData;
	const char *pSkinName = pResult->GetString(0);
	pSelf->SetGameSkinBlacklisted(pSkinName, true);
	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "Gameskin '%s' agregado a la blacklist", pSkinName);
	pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", aBuf);
}

void CAClientGameSkins::ConUnblacklistGameSkin(IConsole::IResult *pResult, void *pUserData)
{
	CAClientGameSkins *pSelf = (CAClientGameSkins *)pUserData;
	const char *pSkinName = pResult->GetString(0);
	pSelf->SetGameSkinBlacklisted(pSkinName, false);
	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "Gameskin '%s' removido de la blacklist", pSkinName);
	pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", aBuf);
}

void CAClientGameSkins::ConToggleBlacklistGameSkin(IConsole::IResult *pResult, void *pUserData)
{
	CAClientGameSkins *pSelf = (CAClientGameSkins *)pUserData;
	const char *pSkinName = pResult->GetString(0);
	pSelf->ToggleGameSkinBlacklist(pSkinName);
	char aBuf[256];
	str_format(aBuf, sizeof(aBuf), "Gameskin '%s' blacklist: %s", pSkinName, pSelf->IsGameSkinBlacklisted(pSkinName) ? "activado" : "desactivado");
	pSelf->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "aclient", aBuf);
}

void CAClientGameSkins::OnConsoleInit()
{
	Console()->Register("reload_remote_gameskins", "", CFGFLAG_CLIENT, ConReloadRemoteGameSkins, this, "Reload custom gameskins for remote players from relay");
	Console()->Register("reload_remote_entities", "", CFGFLAG_CLIENT, ConReloadRemoteEntities, this, "Reload custom entities and gameskins for remote players from relay");
	Console()->Register("set_player_gameskin", "i[id] s[skin]", CFGFLAG_CLIENT, ConSetPlayerGameSkin, this, "Set custom gameskin for a specific player (for testing)");
	Console()->Register("set_player_entities", "i[id] s[entities]", CFGFLAG_CLIENT, ConSetPlayerEntities, this, "Set custom entities for a specific player (for testing)");
	Console()->Register("cl_blacklist_gameskin", "s[skin]", CFGFLAG_CLIENT, ConBlacklistGameSkin, this, "Blacklist a gameskin");
	Console()->Register("cl_unblacklist_gameskin", "s[skin]", CFGFLAG_CLIENT, ConUnblacklistGameSkin, this, "Unblacklist a gameskin");
	Console()->Register("cl_toggle_blacklist_gameskin", "s[skin]", CFGFLAG_CLIENT, ConToggleBlacklistGameSkin, this, "Toggle blacklist for a gameskin");
}
