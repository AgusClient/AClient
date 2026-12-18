#ifndef GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_VOICE_TEXT_H
#define GAME_CLIENT_COMPONENTS_TCLIENT_ACLIENT_VOICE_TEXT_H

#include <engine/console.h>
#include <engine/http.h>
#include <engine/shared/protocol.h>
#include <game/client/component.h>

#include <cstdint>
#include <memory>
#include <vector>

class CAClientVoiceText : public CComponent
{
public:
	static constexpr int SAMPLE_RATE = 16000;
	static constexpr int CHANNELS = 1;
	static constexpr int MAX_RECORD_SECONDS = 15;
	static constexpr int MAX_SAMPLES = SAMPLE_RATE * MAX_RECORD_SECONDS;
	static constexpr int MIN_SAMPLES = SAMPLE_RATE / 4; // 0.25s

	enum EState
	{
		STATE_IDLE = 0,
		STATE_RECORDING,
		STATE_TRANSCRIBING,
		STATE_PENDING_CONFIRM,
	};

	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnUpdate() override;
	void OnRender() override;
	void OnStateChange(int NewState, int OldState) override;
	void OnShutdown() override;

	bool IsActive() const { return m_State != STATE_IDLE; }
	bool IsRecording() const { return m_State == STATE_RECORDING; }
	bool HasPendingConfirm() const { return m_State == STATE_PENDING_CONFIRM; }
	void Cancel();

private:
	static void ConVoiceText(IConsole::IResult *pResult, void *pUserData);
	static void ConVoiceTextCancel(IConsole::IResult *pResult, void *pUserData);

	void StartRecording();
	void StopRecordingAndTranscribe();
	void CloseCaptureDevice();
	void SendTranscribeRequest(const std::vector<unsigned char> &vWav);
	void ConfirmAndSend();
	void SetStatusBanner(const char *pText, bool IsError, float Seconds);

	EState m_State = STATE_IDLE;
	bool m_IgnoreNextRelease = false;
	uint32_t m_CaptureDevice = 0;
	std::vector<int16_t> m_vPcmSamples;
	float m_MicLevel = 0.0f;
	int64_t m_RecordStartTime = 0;
	int64_t m_ConfirmStartTime = 0;
	int64_t m_ConfirmDeadline = 0;
	bool m_PendingTeam = true;
	char m_aPendingText[MAX_CHAT_LENGTH] = {};
	char m_aCachedBindKey[32] = {};
	char m_aStatusBanner[160] = {};
	bool m_StatusBannerError = false;
	int64_t m_StatusBannerUntil = 0;
	std::shared_ptr<IHttpRequest> m_pTranscribeRequest;
};

#endif
