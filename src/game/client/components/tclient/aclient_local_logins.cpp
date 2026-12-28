#include "aclient_local_logins.h"

#include <base/io.h>
#include <base/mem.h>
#include <base/str.h>
#include <base/time.h>
#include <cstdlib>
#include <engine/client.h>
#include <engine/serverbrowser.h>
#include <engine/storage.h>
#include <game/client/gameclient.h>

#include <algorithm>
#include <cctype>

#if defined(_WIN32) || defined(CONF_FAMILY_WINDOWS)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

// Strictly local file. NEVER referenced by aclient_config_sync.cpp or g_Config.
static constexpr const char *AC_LOCAL_LOGINS_FILE = "ac_server_logins.dat";
static constexpr const char *DPAPI_PREFIX = "DPAPI1:";
static constexpr const char *PLAIN_PREFIX = "PLAIN1:";

namespace
{
#if defined(_WIN32) || defined(CONF_FAMILY_WINDOWS)
	using FnCryptProtectData = BOOL(WINAPI *)(DATA_BLOB *, LPCWSTR, DATA_BLOB *, PVOID, PVOID, DWORD, DATA_BLOB *);
	using FnCryptUnprotectData = BOOL(WINAPI *)(DATA_BLOB *, LPWSTR *, DATA_BLOB *, PVOID, PVOID, DWORD, DATA_BLOB *);

	struct CDpapiLoader
	{
		HMODULE m_hCrypt32 = nullptr;
		FnCryptProtectData m_pProtect = nullptr;
		FnCryptUnprotectData m_pUnprotect = nullptr;

		CDpapiLoader()
		{
			m_hCrypt32 = LoadLibraryW(L"crypt32.dll");
			if(m_hCrypt32)
			{
				m_pProtect = reinterpret_cast<FnCryptProtectData>(GetProcAddress(m_hCrypt32, "CryptProtectData"));
				m_pUnprotect = reinterpret_cast<FnCryptUnprotectData>(GetProcAddress(m_hCrypt32, "CryptUnprotectData"));
			}
		}

		~CDpapiLoader()
		{
			if(m_hCrypt32)
				FreeLibrary(m_hCrypt32);
		}

		bool Ready() const { return m_pProtect != nullptr && m_pUnprotect != nullptr; }
	};

	CDpapiLoader &GetDpapi()
	{
		static CDpapiLoader s_Dpapi;
		return s_Dpapi;
	}
#endif

	std::string BytesToHex(const uint8_t *pData, size_t Len)
	{
		static constexpr const char s_aHex[] = "0123456789abcdef";
		std::string Out;
		Out.reserve(Len * 2);
		for(size_t i = 0; i < Len; ++i)
		{
			Out.push_back(s_aHex[(pData[i] >> 4) & 0xF]);
			Out.push_back(s_aHex[pData[i] & 0xF]);
		}
		return Out;
	}

	int HexNibble(char c)
	{
		if(c >= '0' && c <= '9')
			return c - '0';
		if(c >= 'a' && c <= 'f')
			return 10 + (c - 'a');
		if(c >= 'A' && c <= 'F')
			return 10 + (c - 'A');
		return -1;
	}

	bool HexToBytes(const char *pHex, std::vector<uint8_t> &Out)
	{
		Out.clear();
		if(!pHex)
			return false;
		const size_t Len = str_length(pHex);
		if(Len == 0 || (Len & 1) != 0)
			return false;
		Out.reserve(Len / 2);
		for(size_t i = 0; i < Len; i += 2)
		{
			const int Hi = HexNibble(pHex[i]);
			const int Lo = HexNibble(pHex[i + 1]);
			if(Hi < 0 || Lo < 0)
			{
				Out.clear();
				return false;
			}
			Out.push_back(static_cast<uint8_t>((Hi << 4) | Lo));
		}
		return true;
	}

	bool EqualsNoCase(const char *pA, const char *pB)
	{
		return pA && pB && str_comp_nocase(pA, pB) == 0;
	}

	bool StartsWithNoCase(const char *pStr, const char *pPrefix)
	{
		if(!pStr || !pPrefix || pPrefix[0] == '\0')
			return false;
		while(*pPrefix != '\0')
		{
			if(*pStr == '\0')
				return false;
			if(std::tolower(static_cast<unsigned char>(*pStr)) != std::tolower(static_cast<unsigned char>(*pPrefix)))
				return false;
			++pStr;
			++pPrefix;
		}
		return true;
	}
}

CAClientLocalLogins::~CAClientLocalLogins()
{
	for(SEntry &Entry : m_vEntries)
		WipeMemory(Entry.m_aSecret, sizeof(Entry.m_aSecret));
}

void CAClientLocalLogins::WipeMemory(void *pBuf, size_t Size)
{
	if(!pBuf || Size == 0)
		return;
#if defined(_WIN32) || defined(CONF_FAMILY_WINDOWS)
	SecureZeroMemory(pBuf, Size);
#else
	volatile uint8_t *p = static_cast<volatile uint8_t *>(pBuf);
	for(size_t i = 0; i < Size; ++i)
		p[i] = 0;
#endif
}

bool CAClientLocalLogins::UsesDpapi() const
{
#if defined(_WIN32) || defined(CONF_FAMILY_WINDOWS)
	return GetDpapi().Ready();
#else
	return false;
#endif
}

const char *CAClientLocalLogins::GetMatchTypeLabel(EMatchType Type)
{
	switch(Type)
	{
	case MATCH_COMMUNITY:
		return "Comunidad";
	case MATCH_ADDRESS:
		return "IP:Puerto";
	case MATCH_NAME:
		return "Nombre";
	case MATCH_GAMETYPE:
		return "Gametype";
	default:
		return "Comunidad";
	}
}

void CAClientLocalLogins::SanitizeLineField(char *pDst, size_t DstSize, const char *pSrc)
{
	if(!pDst || DstSize == 0)
		return;
	pDst[0] = '\0';
	if(!pSrc)
		return;

	size_t w = 0;
	for(size_t r = 0; pSrc[r] != '\0' && w + 1 < DstSize; ++r)
	{
		char c = pSrc[r];
		if(c == '\r' || c == '\n' || c == '\t')
			c = ' ';
		pDst[w++] = c;
	}
	pDst[w] = '\0';
}

std::string CAClientLocalLogins::ProtectSecret(const char *pPlain)
{
	if(!pPlain || pPlain[0] == '\0')
		return {};

	const size_t PlainLen = str_length(pPlain);
#if defined(_WIN32) || defined(CONF_FAMILY_WINDOWS)
	CDpapiLoader &Dpapi = GetDpapi();
	if(Dpapi.Ready())
	{
		DATA_BLOB InBlob{};
		InBlob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(pPlain));
		InBlob.cbData = static_cast<DWORD>(PlainLen);

		DATA_BLOB OutBlob{};
		if(Dpapi.m_pProtect(&InBlob, L"AClientLocalServerLogin", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &OutBlob))
		{
			std::string Result = DPAPI_PREFIX;
			Result += BytesToHex(OutBlob.pbData, OutBlob.cbData);
			WipeMemory(OutBlob.pbData, OutBlob.cbData);
			LocalFree(OutBlob.pbData);
			return Result;
		}
	}
#endif
	std::string Fallback = PLAIN_PREFIX;
	Fallback += BytesToHex(reinterpret_cast<const uint8_t *>(pPlain), PlainLen);
	return Fallback;
}

bool CAClientLocalLogins::UnprotectSecret(const char *pEncoded, char *pOutPlain, size_t OutSize)
{
	if(!pEncoded || !pOutPlain || OutSize == 0)
		return false;
	pOutPlain[0] = '\0';

	const size_t DpapiPrefixLen = str_length(DPAPI_PREFIX);
	if(str_comp_num(pEncoded, DPAPI_PREFIX, DpapiPrefixLen) == 0)
	{
#if defined(_WIN32) || defined(CONF_FAMILY_WINDOWS)
		CDpapiLoader &Dpapi = GetDpapi();
		if(!Dpapi.Ready())
			return false;

		std::vector<uint8_t> vCipher;
		if(!HexToBytes(pEncoded + DpapiPrefixLen, vCipher) || vCipher.empty())
			return false;

		DATA_BLOB InBlob{};
		InBlob.pbData = vCipher.data();
		InBlob.cbData = static_cast<DWORD>(vCipher.size());

		DATA_BLOB OutBlob{};
		if(!Dpapi.m_pUnprotect(&InBlob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &OutBlob))
			return false;

		const size_t CopyLen = std::min(static_cast<size_t>(OutBlob.cbData), OutSize - 1);
		mem_copy(pOutPlain, OutBlob.pbData, CopyLen);
		pOutPlain[CopyLen] = '\0';
		WipeMemory(OutBlob.pbData, OutBlob.cbData);
		LocalFree(OutBlob.pbData);
		return pOutPlain[0] != '\0';
#else
		return false;
#endif
	}

	const size_t PlainPrefixLen = str_length(PLAIN_PREFIX);
	if(str_comp_num(pEncoded, PLAIN_PREFIX, PlainPrefixLen) == 0)
	{
		std::vector<uint8_t> vRaw;
		if(!HexToBytes(pEncoded + PlainPrefixLen, vRaw) || vRaw.empty())
			return false;
		const size_t CopyLen = std::min(vRaw.size(), OutSize - 1);
		mem_copy(pOutPlain, vRaw.data(), CopyLen);
		pOutPlain[CopyLen] = '\0';
		WipeMemory(vRaw.data(), vRaw.size());
		return pOutPlain[0] != '\0';
	}

	return false;
}

void CAClientLocalLogins::OnInit()
{
	ResetConnectionState();
	Load();
}

void CAClientLocalLogins::OnConsoleInit()
{
	Console()->Register("ac_login", "", CFGFLAG_CLIENT, ConLoginNow, this, "Enviar /login local para el servidor actual sin exponer la clave");
}

void CAClientLocalLogins::ResetConnectionState()
{
	m_LoginSentForConnection = false;
	m_SearchTimedOut = false;
	m_ConnectTime = 0;
	m_LastCheckTime = 0;
	m_PendingSendTime = 0;
	m_PendingEntryIndex = -1;
	m_aLastAddress[0] = '\0';
}

void CAClientLocalLogins::OnMapLoad()
{
	if(Client()->State() == IClient::STATE_ONLINE)
	{
		const char *pAddr = Client()->ConnectAddressString();
		if(!m_aLastAddress[0] || !pAddr || str_comp(m_aLastAddress, pAddr) != 0)
		{
			ResetConnectionState();
			if(pAddr)
				str_copy(m_aLastAddress, pAddr, sizeof(m_aLastAddress));
			m_ConnectTime = time_get();
		}
	}
	else
	{
		ResetConnectionState();
	}
}

void CAClientLocalLogins::OnStateChange(int NewState, int OldState)
{
	if(NewState == IClient::STATE_ONLINE)
	{
		ResetConnectionState();
		const char *pAddr = Client()->ConnectAddressString();
		if(pAddr)
			str_copy(m_aLastAddress, pAddr, sizeof(m_aLastAddress));
		m_ConnectTime = time_get();
	}
	else if(OldState == IClient::STATE_ONLINE)
	{
		ResetConnectionState();
	}
}

bool CAClientLocalLogins::Load()
{
	for(SEntry &Entry : m_vEntries)
		WipeMemory(Entry.m_aSecret, sizeof(Entry.m_aSecret));
	m_vEntries.clear();

	char *pData = Storage()->ReadFileStr(AC_LOCAL_LOGINS_FILE, IStorage::TYPE_SAVE);
	if(!pData)
		return false;

	// Format per line (tab-separated): type\tauto\tpattern\tlabel\tencoded_secret
	const char *pCur = pData;
	while(*pCur != '\0')
	{
		const char *pLineEnd = pCur;
		while(*pLineEnd != '\0' && *pLineEnd != '\n' && *pLineEnd != '\r')
			++pLineEnd;

		const size_t Len = static_cast<size_t>(pLineEnd - pCur);
		if(Len > 0)
		{
			std::string Line(pCur, Len);
			std::vector<std::string> vParts;
			size_t Pos = 0;
			while(vParts.size() < 5)
			{
				const size_t Tab = Line.find('\t', Pos);
				if(Tab == std::string::npos)
				{
					vParts.push_back(Line.substr(Pos));
					break;
				}
				vParts.push_back(Line.substr(Pos, Tab - Pos));
				Pos = Tab + 1;
			}

			if(vParts.size() == 5)
			{
				SEntry Entry;
				const int TypeInt = str_toint(vParts[0].c_str());
				if(TypeInt >= 0 && TypeInt < MATCH_COUNT)
					Entry.m_Type = static_cast<EMatchType>(TypeInt);
				Entry.m_AutoSend = (str_toint(vParts[1].c_str()) != 0);
				SanitizeLineField(Entry.m_aPattern, sizeof(Entry.m_aPattern), vParts[2].c_str());
				SanitizeLineField(Entry.m_aLabel, sizeof(Entry.m_aLabel), vParts[3].c_str());
				if(Entry.m_aPattern[0] != '\0' && UnprotectSecret(vParts[4].c_str(), Entry.m_aSecret, sizeof(Entry.m_aSecret)))
				{
					if(Entry.m_aLabel[0] == '\0')
						str_copy(Entry.m_aLabel, Entry.m_aPattern, sizeof(Entry.m_aLabel));
					m_vEntries.push_back(Entry);
				}
				WipeMemory(Entry.m_aSecret, sizeof(Entry.m_aSecret));
			}
		}

		pCur = pLineEnd;
		while(*pCur == '\n' || *pCur == '\r')
			++pCur;
	}

	WipeMemory(pData, str_length(pData));
	free(pData);
	return true;
}

bool CAClientLocalLogins::Save() const
{
	IOHANDLE File = Storage()->OpenFile(AC_LOCAL_LOGINS_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return false;

	for(const SEntry &Entry : m_vEntries)
	{
		if(Entry.m_aPattern[0] == '\0' || Entry.m_aSecret[0] == '\0')
			continue;

		const std::string Encoded = ProtectSecret(Entry.m_aSecret);
		if(Encoded.empty())
			continue;

		char aHeader[256];
		str_format(aHeader, sizeof(aHeader), "%d\t%d\t%s\t%s\t",
			static_cast<int>(Entry.m_Type),
			Entry.m_AutoSend ? 1 : 0,
			Entry.m_aPattern,
			Entry.m_aLabel);
		io_write(File, aHeader, static_cast<unsigned>(str_length(aHeader)));
		io_write(File, Encoded.c_str(), static_cast<unsigned>(Encoded.size()));
		io_write(File, "\n", 1);
	}
	io_close(File);
	return true;
}

bool CAClientLocalLogins::AddOrUpdateEntry(EMatchType Type, const char *pPattern, const char *pLabel, const char *pSecret, bool AutoSend)
{
	char aCleanPattern[128];
	char aCleanLabel[64];
	char aCleanSecret[128];
	SanitizeLineField(aCleanPattern, sizeof(aCleanPattern), pPattern);
	SanitizeLineField(aCleanLabel, sizeof(aCleanLabel), pLabel);
	SanitizeLineField(aCleanSecret, sizeof(aCleanSecret), pSecret);

	// Strip optional leading "/login " if the user pasted the full command.
	if(StartsWithNoCase(aCleanSecret, "/login "))
	{
		char aStripped[128];
		str_copy(aStripped, aCleanSecret + 7, sizeof(aStripped));
		str_copy(aCleanSecret, aStripped, sizeof(aCleanSecret));
		WipeMemory(aStripped, sizeof(aStripped));
	}

	if(aCleanPattern[0] == '\0' || aCleanSecret[0] == '\0')
	{
		WipeMemory(aCleanSecret, sizeof(aCleanSecret));
		return false;
	}

	if(aCleanLabel[0] == '\0')
		str_copy(aCleanLabel, aCleanPattern, sizeof(aCleanLabel));

	bool Updated = false;
	for(size_t i = 0; i < m_vEntries.size(); ++i)
	{
		SEntry &Entry = m_vEntries[i];
		if(Entry.m_Type == Type && EqualsNoCase(Entry.m_aPattern, aCleanPattern))
		{
			str_copy(Entry.m_aLabel, aCleanLabel, sizeof(Entry.m_aLabel));
			WipeMemory(Entry.m_aSecret, sizeof(Entry.m_aSecret));
			str_copy(Entry.m_aSecret, aCleanSecret, sizeof(Entry.m_aSecret));
			Entry.m_AutoSend = AutoSend;
			if(!AutoSend && m_PendingEntryIndex == static_cast<int>(i))
			{
				m_PendingEntryIndex = -1;
				m_PendingSendTime = 0;
			}
			Updated = true;
			break;
		}
	}

	if(!Updated)
	{
		SEntry Entry;
		Entry.m_Type = Type;
		str_copy(Entry.m_aPattern, aCleanPattern, sizeof(Entry.m_aPattern));
		str_copy(Entry.m_aLabel, aCleanLabel, sizeof(Entry.m_aLabel));
		str_copy(Entry.m_aSecret, aCleanSecret, sizeof(Entry.m_aSecret));
		Entry.m_AutoSend = AutoSend;
		m_vEntries.push_back(Entry);
		WipeMemory(Entry.m_aSecret, sizeof(Entry.m_aSecret));
	}

	WipeMemory(aCleanSecret, sizeof(aCleanSecret));
	Save();
	return true;
}

bool CAClientLocalLogins::RemoveEntry(size_t Index)
{
	if(Index >= m_vEntries.size())
		return false;
	WipeMemory(m_vEntries[Index].m_aSecret, sizeof(m_vEntries[Index].m_aSecret));
	m_vEntries.erase(m_vEntries.begin() + static_cast<ptrdiff_t>(Index));
	if(m_PendingEntryIndex == static_cast<int>(Index))
	{
		m_PendingEntryIndex = -1;
		m_PendingSendTime = 0;
	}
	else if(m_PendingEntryIndex > static_cast<int>(Index))
	{
		--m_PendingEntryIndex;
	}
	Save();
	return true;
}

bool CAClientLocalLogins::ToggleAutoSend(size_t Index)
{
	if(Index >= m_vEntries.size())
		return false;
	m_vEntries[Index].m_AutoSend = !m_vEntries[Index].m_AutoSend;
	if(m_PendingEntryIndex == static_cast<int>(Index) && !m_vEntries[Index].m_AutoSend)
	{
		m_PendingEntryIndex = -1;
		m_PendingSendTime = 0;
	}
	Save();
	return m_vEntries[Index].m_AutoSend;
}

int CAClientLocalLogins::FindBestMatchingEntryIndex() const
{
	if(m_vEntries.empty() || Client()->State() != IClient::STATE_ONLINE)
		return -1;

	const CServerInfo &Info = Client()->ServerInfo();
	const char *pAddr = Client()->ConnectAddressString();
	const char *pCommunity = Info.m_aCommunityId;
	const char *pName = Info.m_aName;
	const char *pGameType = Info.m_aGameType;

	int BestIdx = -1;
	int BestScore = 0;

	for(size_t i = 0; i < m_vEntries.size(); ++i)
	{
		const SEntry &Entry = m_vEntries[i];
		if(Entry.m_aPattern[0] == '\0' || Entry.m_aSecret[0] == '\0')
			continue;

		int Score = 0;
		if(Entry.m_Type == MATCH_ADDRESS && pAddr && pAddr[0] != '\0')
		{
			if(EqualsNoCase(pAddr, Entry.m_aPattern))
			{
				Score = 400; // Exact ip:port match
			}
			else if(StartsWithNoCase(pAddr, Entry.m_aPattern))
			{
				const size_t PatLen = str_length(Entry.m_aPattern);
				const char Next = pAddr[PatLen];
				// Prevent partial octet leaks (e.g. 1.2.3.4 must not match 1.2.3.45:8303)
				if(Entry.m_aPattern[PatLen - 1] == '.' || Next == '\0' || Next == ':' || Next == '.')
					Score = 300; // IP prefix match
			}
		}
		else if(Entry.m_Type == MATCH_COMMUNITY && pCommunity && pCommunity[0] != '\0' && !EqualsNoCase(pCommunity, IServerBrowser::COMMUNITY_NONE))
		{
			if(EqualsNoCase(pCommunity, Entry.m_aPattern))
				Score = 200;
		}
		else if(Entry.m_Type == MATCH_GAMETYPE && pGameType && pGameType[0] != '\0')
		{
			if(EqualsNoCase(pGameType, Entry.m_aPattern))
				Score = 150;
		}
		else if(Entry.m_Type == MATCH_NAME && pName && pName[0] != '\0')
		{
			if(str_find_nocase(pName, Entry.m_aPattern) != nullptr)
				Score = 100;
		}

		if(Score > BestScore)
		{
			BestScore = Score;
			BestIdx = static_cast<int>(i);
		}
	}

	return BestIdx;
}

void CAClientLocalLogins::DispatchEntry(size_t Index, bool Manual)
{
	if(Index >= m_vEntries.size() || Client()->State() != IClient::STATE_ONLINE)
		return;

	const int64_t Now = time_get();
	const int64_t Freq = time_freq();
	if(Manual && m_LastManualSendTime != 0 && (Now - m_LastManualSendTime) < (Freq * 3) / 2)
		return;

	const SEntry &Entry = m_vEntries[Index];
	if(Entry.m_aSecret[0] == '\0' || (!Manual && !Entry.m_AutoSend))
		return;

	char aCmd[192];
	str_format(aCmd, sizeof(aCmd), "/login %s", Entry.m_aSecret);
	GameClient()->m_Chat.SendChat(0, aCmd);
	WipeMemory(aCmd, sizeof(aCmd));

	m_LoginSentForConnection = true;
	m_PendingSendTime = 0;
	m_PendingEntryIndex = -1;
	if(Manual)
		m_LastManualSendTime = Now;

	char aNotice[128];
	str_format(aNotice, sizeof(aNotice), "[AClient] Login local enviado para %s.", Entry.m_aLabel);
	GameClient()->Echo(aNotice);
}

bool CAClientLocalLogins::SendEntryNow(size_t Index)
{
	if(Index >= m_vEntries.size() || Client()->State() != IClient::STATE_ONLINE)
		return false;
	DispatchEntry(Index, true);
	return true;
}

bool CAClientLocalLogins::SendForCurrentServer(bool Manual)
{
	const int Idx = FindBestMatchingEntryIndex();
	if(Idx < 0)
	{
		if(Manual)
			GameClient()->Echo("[AClient] No hay login local guardado para este servidor.");
		return false;
	}
	DispatchEntry(static_cast<size_t>(Idx), Manual);
	return true;
}

void CAClientLocalLogins::OnServerChatMessage(const char *pMessage)
{
	if(!pMessage || m_LoginSentForConnection || m_vEntries.empty())
		return;
	if(Client()->State() != IClient::STATE_ONLINE)
		return;
	if(!str_find_nocase(pMessage, "/login"))
		return;

	const int Idx = FindBestMatchingEntryIndex();
	if(Idx >= 0 && m_vEntries[Idx].m_AutoSend)
	{
		const int64_t Soon = time_get() + time_freq() / 2;
		m_PendingEntryIndex = Idx;
		if(m_PendingSendTime == 0 || Soon < m_PendingSendTime)
			m_PendingSendTime = Soon;
	}
}

void CAClientLocalLogins::OnRender()
{
	// Zero-syscall O(1) steady-state fast path
	if(m_LoginSentForConnection || m_vEntries.empty() || (m_SearchTimedOut && m_PendingSendTime == 0))
		return;
	if(Client()->State() != IClient::STATE_ONLINE)
		return;

	const int64_t Now = time_get();
	const int64_t Freq = time_freq();

	if(m_PendingSendTime > 0 && m_PendingEntryIndex >= 0)
	{
		if(Now >= m_PendingSendTime)
			DispatchEntry(static_cast<size_t>(m_PendingEntryIndex), false);
		return;
	}

	if(m_ConnectTime == 0)
		m_ConnectTime = Now;

	// Cheap check at most twice per second while waiting for ServerInfo().
	if(m_LastCheckTime != 0 && (Now - m_LastCheckTime) < Freq / 2)
		return;
	m_LastCheckTime = Now;

	const int Idx = FindBestMatchingEntryIndex();
	if(Idx >= 0 && m_vEntries[Idx].m_AutoSend)
	{
		m_PendingEntryIndex = Idx;
		m_PendingSendTime = Now + Freq * 2;
		return;
	}

	// Stop polling immediately once ServerInfo has arrived and did not match, or after 15s
	const CServerInfo &Info = Client()->ServerInfo();
	if(Info.m_aName[0] != '\0' || (Now - m_ConnectTime) > Freq * 15)
		m_SearchTimedOut = true;
}

void CAClientLocalLogins::ConLoginNow(IConsole::IResult *pResult, void *pUserData)
{
	CAClientLocalLogins *pSelf = static_cast<CAClientLocalLogins *>(pUserData);
	pSelf->SendForCurrentServer(true);
}
