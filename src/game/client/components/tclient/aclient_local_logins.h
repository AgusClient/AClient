#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_LOCAL_LOGINS_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_LOCAL_LOGINS_H

#include <engine/console.h>
#include <game/client/component.h>

#include <cstdint>
#include <string>
#include <vector>

class CAClientLocalLogins : public CComponent
{
public:
	enum EMatchType
	{
		MATCH_COMMUNITY = 0,
		MATCH_ADDRESS = 1,
		MATCH_NAME = 2,
		MATCH_GAMETYPE = 3,
		MATCH_COUNT
	};

	struct SEntry
	{
		EMatchType m_Type = MATCH_COMMUNITY;
		char m_aPattern[128] = {};
		char m_aLabel[64] = {};
		char m_aSecret[128] = {};
		bool m_AutoSend = true;
	};

	~CAClientLocalLogins() override;

	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnConsoleInit() override;
	void OnMapLoad() override;
	void OnStateChange(int NewState, int OldState) override;
	void OnRender() override;

	void ResetConnectionState();
	void OnServerChatMessage(const char *pMessage);

	bool Load();
	bool Save() const;

	bool AddOrUpdateEntry(EMatchType Type, const char *pPattern, const char *pLabel, const char *pSecret, bool AutoSend);
	bool RemoveEntry(size_t Index);
	bool ToggleAutoSend(size_t Index);
	bool SendEntryNow(size_t Index);
	bool SendForCurrentServer(bool Manual);

	int FindBestMatchingEntryIndex() const;
	const std::vector<SEntry> &GetEntries() const { return m_vEntries; }
	bool UsesDpapi() const;

	static const char *GetMatchTypeLabel(EMatchType Type);

private:
	static void WipeMemory(void *pBuf, size_t Size);
	static std::string ProtectSecret(const char *pPlain);
	static bool UnprotectSecret(const char *pEncoded, char *pOutPlain, size_t OutSize);
	static void SanitizeLineField(char *pDst, size_t DstSize, const char *pSrc);

	void DispatchEntry(size_t Index, bool Manual);
	static void ConLoginNow(IConsole::IResult *pResult, void *pUserData);

	std::vector<SEntry> m_vEntries;

	bool m_LoginSentForConnection = false;
	bool m_SearchTimedOut = false;
	int64_t m_ConnectTime = 0;
	int64_t m_LastCheckTime = 0;
	int64_t m_PendingSendTime = 0;
	int64_t m_LastManualSendTime = 0;
	int m_PendingEntryIndex = -1;
	char m_aLastAddress[128] = {};
};

#endif
