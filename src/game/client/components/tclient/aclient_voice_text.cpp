#include "aclient_voice_text.h"
#include "aclient_backend.h"

#include <base/math.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/shared/json.h>
#include <engine/textrender.h>

#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/localization.h>
#include <game/version.h>

#include <SDL.h>
#include <SDL_audio.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
	constexpr int CAPTURE_CHUNK_SAMPLES = 512;
	constexpr int16_t SILENCE_SAMPLE_THRESHOLD = 350;
	constexpr int16_t SILENCE_PEAK_MIN = 400;
	constexpr size_t SILENCE_MARGIN_SAMPLES = 2560; // 160 ms at 16 kHz
	constexpr size_t MIN_TRIMMED_SAMPLES = 2400; // 150 ms at 16 kHz
	constexpr const char *MULTIPART_BOUNDARY = "----AClientVoiceTextBoundary";

	void WriteU16LE(unsigned char *pDst, uint16_t v)
	{
		pDst[0] = (unsigned char)(v & 0xFF);
		pDst[1] = (unsigned char)((v >> 8) & 0xFF);
	}

	void WriteU32LE(unsigned char *pDst, uint32_t v)
	{
		pDst[0] = (unsigned char)(v & 0xFF);
		pDst[1] = (unsigned char)((v >> 8) & 0xFF);
		pDst[2] = (unsigned char)((v >> 16) & 0xFF);
		pDst[3] = (unsigned char)((v >> 24) & 0xFF);
	}

	void SanitizeTranscript(const char *pSrc, char *pDst, int DstSize)
	{
		if(!pDst || DstSize <= 0)
			return;
		pDst[0] = '\0';
		if(!pSrc)
			return;

		int Out = 0;
		bool PrevSpace = true;
		for(int i = 0; pSrc[i] != '\0' && Out < DstSize - 1; ++i)
		{
			const unsigned char c = (unsigned char)pSrc[i];
			if(c == '\r' || c == '\n' || c == '\t' || c == ' ')
			{
				if(!PrevSpace)
				{
					pDst[Out++] = ' ';
					PrevSpace = true;
				}
				continue;
			}
			if(c < 0x20)
				continue;
			pDst[Out++] = (char)c;
			PrevSpace = false;
		}
		while(Out > 0 && pDst[Out - 1] == ' ')
			--Out;

		// Avoid cutting inside a multi-byte UTF-8 sequence when truncated at DstSize - 1
		if(Out > 0 && Out == DstSize - 1)
		{
			int Back = Out - 1;
			while(Back >= 0 && ((unsigned char)pDst[Back] & 0xC0) == 0x80)
				--Back;
			if(Back >= 0)
			{
				const unsigned char Lead = (unsigned char)pDst[Back];
				int ExpectedLen = 1;
				if((Lead & 0xE0) == 0xC0)
					ExpectedLen = 2;
				else if((Lead & 0xF0) == 0xE0)
					ExpectedLen = 3;
				else if((Lead & 0xF8) == 0xF0)
					ExpectedLen = 4;
				if(Back + ExpectedLen > Out)
					Out = Back;
			}
		}
		pDst[Out] = '\0';
	}

	void NormalizeLangCode(const char *pSrc, char *pDst, int DstSize)
	{
		if(!pDst || DstSize <= 0)
			return;
		pDst[0] = '\0';
		if(!pSrc)
			return;
		char aClean[16] = {};
		int Len = 0;
		for(int i = 0; pSrc[i] != '\0' && Len < (int)sizeof(aClean) - 1; ++i)
		{
			const char c = pSrc[i];
			if(c >= 'A' && c <= 'Z')
				aClean[Len++] = (char)(c - 'A' + 'a');
			else if(c >= 'a' && c <= 'z')
				aClean[Len++] = c;
		}
		aClean[Len] = '\0';
		if(Len == 2 && str_comp(aClean, "au") != 0)
			str_copy(pDst, aClean, DstSize);
		else if(str_comp(aClean, "auto") == 0)
			str_copy(pDst, "auto", DstSize);
	}

	void AppendStr(std::vector<unsigned char> &vOut, const char *pStr)
	{
		const size_t Len = std::strlen(pStr);
		vOut.insert(vOut.end(), (const unsigned char *)pStr, (const unsigned char *)pStr + Len);
	}

	void AppendFormField(std::vector<unsigned char> &vOut, const char *pName, const char *pValue)
	{
		AppendStr(vOut, "--");
		AppendStr(vOut, MULTIPART_BOUNDARY);
		AppendStr(vOut, "\r\nContent-Disposition: form-data; name=\"");
		AppendStr(vOut, pName);
		AppendStr(vOut, "\"\r\n\r\n");
		AppendStr(vOut, pValue);
		AppendStr(vOut, "\r\n");
	}
}

void CAClientVoiceText::OnConsoleInit()
{
	Console()->Register("+ac_voice_text", "", CFGFLAG_CLIENT, ConVoiceText, this, "Hold to dictate chat message with voice, release to transcribe, press again to confirm");
	Console()->Register("ac_voice_text_cancel", "", CFGFLAG_CLIENT, ConVoiceTextCancel, this, "Cancel active voice-to-text recording or pending confirmation");
}

void CAClientVoiceText::ConVoiceText(IConsole::IResult *pResult, void *pUserData)
{
	CAClientVoiceText *pSelf = (CAClientVoiceText *)pUserData;
	const bool Pressed = pResult->GetInteger(0) != 0;

	if(!Pressed)
	{
		if(pSelf->m_IgnoreNextRelease)
		{
			pSelf->m_IgnoreNextRelease = false;
			return;
		}
		if(pSelf->m_State == STATE_RECORDING)
		{
			pSelf->StopRecordingAndTranscribe();
		}
		return;
	}

	if(!g_Config.m_AcVoiceTextEnabled)
		return;
	if(pSelf->Client()->State() != IClient::STATE_ONLINE)
		return;

	if(pSelf->m_State == STATE_PENDING_CONFIRM)
	{
		pSelf->ConfirmAndSend();
		pSelf->m_IgnoreNextRelease = true;
		return;
	}

	if(pSelf->m_State == STATE_IDLE)
	{
		pSelf->StartRecording();
	}
}

void CAClientVoiceText::ConVoiceTextCancel(IConsole::IResult *pResult, void *pUserData)
{
	CAClientVoiceText *pSelf = (CAClientVoiceText *)pUserData;
	pSelf->Cancel();
}

void CAClientVoiceText::SetStatusBanner(const char *pText, bool IsError, float Seconds)
{
	str_copy(m_aStatusBanner, pText);
	m_StatusBannerError = IsError;
	m_StatusBannerUntil = time_get() + (int64_t)((double)time_freq() * (double)Seconds);
}

void CAClientVoiceText::CloseCaptureDevice()
{
	if(m_CaptureDevice != 0)
	{
		SDL_CloseAudioDevice((SDL_AudioDeviceID)m_CaptureDevice);
		m_CaptureDevice = 0;
	}
}

void CAClientVoiceText::Cancel()
{
	const bool WasActive = (m_State != STATE_IDLE);
	CloseCaptureDevice();
	if(m_pTranscribeRequest)
	{
		m_pTranscribeRequest->Abort();
		m_pTranscribeRequest = nullptr;
	}
	m_vPcmSamples.clear();
	m_aPendingText[0] = '\0';
	m_MicLevel = 0.0f;
	m_IgnoreNextRelease = false;
	m_State = STATE_IDLE;
	if(WasActive)
		SetStatusBanner(TCLocalize("Dictado cancelado"), false, 1.5f);
}

void CAClientVoiceText::OnStateChange(int NewState, int OldState)
{
	if(NewState != IClient::STATE_ONLINE)
	{
		CloseCaptureDevice();
		if(m_pTranscribeRequest)
		{
			m_pTranscribeRequest->Abort();
			m_pTranscribeRequest = nullptr;
		}
		m_vPcmSamples.clear();
		m_aPendingText[0] = '\0';
		m_MicLevel = 0.0f;
		m_IgnoreNextRelease = false;
		m_State = STATE_IDLE;
		m_StatusBannerUntil = 0;
	}
}

void CAClientVoiceText::OnShutdown()
{
	CloseCaptureDevice();
	if(m_pTranscribeRequest)
	{
		m_pTranscribeRequest->Abort();
		m_pTranscribeRequest = nullptr;
	}
	m_vPcmSamples.clear();
	m_State = STATE_IDLE;
}

void CAClientVoiceText::StartRecording()
{
	CloseCaptureDevice();
	if(m_pTranscribeRequest)
	{
		m_pTranscribeRequest->Abort();
		m_pTranscribeRequest = nullptr;
	}

	if(SDL_WasInit(SDL_INIT_AUDIO) == 0)
	{
		if(SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
		{
			SetStatusBanner(TCLocalize("No se pudo iniciar audio"), true, 3.0f);
			m_State = STATE_IDLE;
			return;
		}
	}

	SDL_AudioSpec WantCapture = {};
	WantCapture.freq = SAMPLE_RATE;
	WantCapture.format = AUDIO_S16SYS;
	WantCapture.channels = CHANNELS;
	WantCapture.samples = CAPTURE_CHUNK_SAMPLES;
	WantCapture.callback = nullptr;

	SDL_AudioSpec HaveCapture = {};
	const char *pWanted = g_Config.m_AcVoiceMicDevice[0] != '\0' ? g_Config.m_AcVoiceMicDevice : nullptr;
	m_CaptureDevice = SDL_OpenAudioDevice(pWanted, 1, &WantCapture, &HaveCapture, 0);
	if(m_CaptureDevice == 0 && pWanted != nullptr)
	{
		m_CaptureDevice = SDL_OpenAudioDevice(nullptr, 1, &WantCapture, &HaveCapture, 0);
	}
	if(m_CaptureDevice == 0)
	{
		SetStatusBanner(TCLocalize("No se pudo abrir el microfono"), true, 3.0f);
		m_State = STATE_IDLE;
		return;
	}

	SDL_ClearQueuedAudio((SDL_AudioDeviceID)m_CaptureDevice);
	SDL_PauseAudioDevice((SDL_AudioDeviceID)m_CaptureDevice, 0);

	m_vPcmSamples.clear();
	if((int)m_vPcmSamples.capacity() < MAX_SAMPLES)
		m_vPcmSamples.reserve(MAX_SAMPLES);

	m_MicLevel = 0.0f;
	m_RecordStartTime = time_get();
	m_StatusBannerUntil = 0;
	m_aPendingText[0] = '\0';
	m_PendingTeam = (g_Config.m_AcVoiceTextChannel == 0);
	m_State = STATE_RECORDING;
}

void CAClientVoiceText::StopRecordingAndTranscribe()
{
	// Drain any last queued audio before closing device
	if(m_CaptureDevice != 0)
	{
		int16_t aTail[CAPTURE_CHUNK_SAMPLES];
		const uint32_t ChunkBytes = sizeof(aTail);
		int TailChunks = 0;
		while(TailChunks < 8 && SDL_GetQueuedAudioSize((SDL_AudioDeviceID)m_CaptureDevice) >= ChunkBytes && (int)m_vPcmSamples.size() < MAX_SAMPLES)
		{
			const uint32_t Got = SDL_DequeueAudio((SDL_AudioDeviceID)m_CaptureDevice, aTail, ChunkBytes);
			if(Got < sizeof(int16_t))
				break;
			const size_t Count = std::min((size_t)(Got / sizeof(int16_t)), (size_t)(MAX_SAMPLES - (int)m_vPcmSamples.size()));
			m_vPcmSamples.insert(m_vPcmSamples.end(), aTail, aTail + Count);
			++TailChunks;
		}
	}
	CloseCaptureDevice();
	m_MicLevel = 0.0f;

	if((int)m_vPcmSamples.size() < MIN_SAMPLES)
	{
		m_vPcmSamples.clear();
		m_State = STATE_IDLE;
		SetStatusBanner(TCLocalize("No se detecto voz"), false, 2.0f);
		return;
	}

	const size_t Total = m_vPcmSamples.size();
	size_t FirstActive = Total;
	size_t LastActive = 0;
	int16_t MaxPeak = 0;
	for(size_t i = 0; i < Total; ++i)
	{
		const int Sample = m_vPcmSamples[i];
		const int AbsSample = Sample < 0 ? -Sample : Sample;
		if(AbsSample > MaxPeak)
			MaxPeak = (int16_t)std::min(AbsSample, 32767);
		if(AbsSample >= SILENCE_SAMPLE_THRESHOLD)
		{
			if(FirstActive == Total)
				FirstActive = i;
			LastActive = i;
		}
	}

	if(MaxPeak < SILENCE_PEAK_MIN || FirstActive >= Total)
	{
		m_vPcmSamples.clear();
		m_State = STATE_IDLE;
		SetStatusBanner(TCLocalize("No se detecto voz"), false, 2.0f);
		return;
	}

	const size_t StartIdx = FirstActive > SILENCE_MARGIN_SAMPLES ? (FirstActive - SILENCE_MARGIN_SAMPLES) : 0;
	const size_t EndIdx = std::min(Total, LastActive + 1 + SILENCE_MARGIN_SAMPLES);
	if(EndIdx <= StartIdx || (EndIdx - StartIdx) < MIN_TRIMMED_SAMPLES)
	{
		m_vPcmSamples.clear();
		m_State = STATE_IDLE;
		SetStatusBanner(TCLocalize("No se detecto voz"), false, 2.0f);
		return;
	}

	const size_t TrimmedSamples = EndIdx - StartIdx;
	const uint32_t DataBytes = (uint32_t)(TrimmedSamples * sizeof(int16_t));
	std::vector<unsigned char> vWav(44 + DataBytes);

	// Standard PCM16 mono 16kHz RIFF/WAVE header (44 bytes)
	std::memcpy(vWav.data() + 0, "RIFF", 4);
	WriteU32LE(vWav.data() + 4, 36 + DataBytes);
	std::memcpy(vWav.data() + 8, "WAVE", 4);
	std::memcpy(vWav.data() + 12, "fmt ", 4);
	WriteU32LE(vWav.data() + 16, 16); // PCM fmt chunk size
	WriteU16LE(vWav.data() + 20, 1); // PCM format
	WriteU16LE(vWav.data() + 22, (uint16_t)CHANNELS);
	WriteU32LE(vWav.data() + 24, (uint32_t)SAMPLE_RATE);
	WriteU32LE(vWav.data() + 28, (uint32_t)(SAMPLE_RATE * CHANNELS * sizeof(int16_t)));
	WriteU16LE(vWav.data() + 32, (uint16_t)(CHANNELS * sizeof(int16_t)));
	WriteU16LE(vWav.data() + 34, 16);
	std::memcpy(vWav.data() + 36, "data", 4);
	WriteU32LE(vWav.data() + 40, DataBytes);

	const int16_t *pSrc = m_vPcmSamples.data() + StartIdx;
	for(size_t i = 0; i < TrimmedSamples; ++i)
	{
		WriteU16LE(vWav.data() + 44 + i * 2, (uint16_t)pSrc[i]);
	}

	m_vPcmSamples.clear();
	SendTranscribeRequest(vWav);
}

void CAClientVoiceText::SendTranscribeRequest(const std::vector<unsigned char> &vWav)
{
	if(vWav.empty())
	{
		m_State = STATE_IDLE;
		return;
	}

	char aLangCode[16] = {};
	NormalizeLangCode(g_Config.m_AcVoiceTextLang, aLangCode, sizeof(aLangCode));

	std::shared_ptr<IHttpRequest> pReq;
	if(g_Config.m_AcVoiceTextApiKey[0] != '\0')
	{
		std::vector<unsigned char> vBody;
		vBody.reserve(vWav.size() + 1024);

		AppendFormField(vBody, "model", "whisper-large-v3-turbo");
		AppendFormField(vBody, "response_format", "json");
		AppendFormField(vBody, "temperature", "0");
		AppendFormField(vBody, "prompt", "DDNet, Gores, hook, freeze, dummy, hammer, solo, team, skip, fail, save");
		if(aLangCode[0] != '\0' && str_comp(aLangCode, "auto") != 0)
			AppendFormField(vBody, "language", aLangCode);

		AppendStr(vBody, "--");
		AppendStr(vBody, MULTIPART_BOUNDARY);
		AppendStr(vBody, "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"audio.wav\"\r\nContent-Type: audio/wav\r\n\r\n");
		vBody.insert(vBody.end(), vWav.begin(), vWav.end());
		AppendStr(vBody, "\r\n--");
		AppendStr(vBody, MULTIPART_BOUNDARY);
		AppendStr(vBody, "--\r\n");

		pReq = HttpPost(AClientBackend::GROQ_TRANSCRIBE_URL, vBody.data(), vBody.size());

		char aContentTypeHeader[128];
		str_format(aContentTypeHeader, sizeof(aContentTypeHeader), "Content-Type: multipart/form-data; boundary=%s", MULTIPART_BOUNDARY);
		pReq->Header(aContentTypeHeader);

		char aAuthHeader[192];
		str_format(aAuthHeader, sizeof(aAuthHeader), "Authorization: Bearer %s", g_Config.m_AcVoiceTextApiKey);
		pReq->Header(aAuthHeader);
	}
	else
	{
		const char *pUrl = g_Config.m_AcVoiceTextUrl[0] != '\0' ? g_Config.m_AcVoiceTextUrl : AClientBackend::VOICE_TEXT_WORKER_URL;
		pReq = HttpPost(pUrl, vWav.data(), vWav.size());
		pReq->Header("Content-Type: audio/wav");
		pReq->Header(AClientBackend::USER_AGENT_HEADER);

		char aVersionHeader[64];
		str_format(aVersionHeader, sizeof(aVersionHeader), "X-AClient-Version: %s", ACLIENT_VERSION);
		pReq->Header(aVersionHeader);

		if(aLangCode[0] != '\0')
		{
			char aLangHeader[48];
			str_format(aLangHeader, sizeof(aLangHeader), "X-AClient-Lang: %s", aLangCode);
			pReq->Header(aLangHeader);
		}
	}

	pReq->Timeout(CTimeout{4000, 15000, 500, 5});
	pReq->IpResolve(IPRESOLVE::V4);
	pReq->LogProgress(HTTPLOG::NONE);
	pReq->FailOnErrorStatus(false);
	pReq->MaxResponseSize(64 * 1024);
	Http()->Run(pReq);

	m_pTranscribeRequest = pReq;
	m_State = STATE_TRANSCRIBING;
}

void CAClientVoiceText::ConfirmAndSend()
{
	if(m_aPendingText[0] != '\0' && Client()->State() == IClient::STATE_ONLINE)
	{
		GameClient()->m_Chat.SendChat(m_PendingTeam ? 1 : 0, m_aPendingText);
		SetStatusBanner(TCLocalize("Mensaje enviado"), false, 1.2f);
	}
	m_aPendingText[0] = '\0';
	m_State = STATE_IDLE;
}

void CAClientVoiceText::OnUpdate()
{
	if(m_State == STATE_IDLE)
		return;

	if(Client()->State() != IClient::STATE_ONLINE)
	{
		OnStateChange(Client()->State(), IClient::STATE_ONLINE);
		return;
	}

	if(m_State == STATE_RECORDING)
	{
		if(m_CaptureDevice == 0)
		{
			m_State = STATE_IDLE;
			return;
		}

		const float MicGain = std::clamp(g_Config.m_AcVoiceMicGain / 100.0f, 0.1f, 4.0f);
		int16_t aChunk[CAPTURE_CHUNK_SAMPLES];
		const uint32_t ChunkBytes = sizeof(aChunk);
		uint32_t Queued = SDL_GetQueuedAudioSize((SDL_AudioDeviceID)m_CaptureDevice);
		int ChunksRead = 0;

		while(Queued >= ChunkBytes && ChunksRead < 8 && (int)m_vPcmSamples.size() < MAX_SAMPLES)
		{
			const uint32_t Got = SDL_DequeueAudio((SDL_AudioDeviceID)m_CaptureDevice, aChunk, ChunkBytes);
			if(Got < ChunkBytes)
				break;
			Queued -= Got;
			++ChunksRead;

			double SumSq = 0.0;
			const int SamplesToKeep = std::min((int)CAPTURE_CHUNK_SAMPLES, MAX_SAMPLES - (int)m_vPcmSamples.size());
			for(int i = 0; i < SamplesToKeep; ++i)
			{
				int Scaled = (int)std::lround((float)aChunk[i] * MicGain);
				Scaled = std::clamp(Scaled, -32768, 32767);
				m_vPcmSamples.push_back((int16_t)Scaled);
				const float Norm = (float)Scaled / 32768.0f;
				SumSq += (double)(Norm * Norm);
			}
			if(SamplesToKeep > 0)
			{
				const float Rms = std::sqrt((float)(SumSq / (double)SamplesToKeep));
				const float DisplayLevel = std::clamp(Rms * 3.5f, 0.0f, 1.0f);
				m_MicLevel = DisplayLevel > m_MicLevel ? DisplayLevel : (m_MicLevel * 0.78f + DisplayLevel * 0.22f);
			}
		}

		if((int)m_vPcmSamples.size() >= MAX_SAMPLES)
		{
			StopRecordingAndTranscribe();
		}
		return;
	}

	if(m_State == STATE_TRANSCRIBING)
	{
		if(!m_pTranscribeRequest)
		{
			m_State = STATE_IDLE;
			return;
		}
		if(!m_pTranscribeRequest->Done())
			return;

		const EHttpState HttpState = m_pTranscribeRequest->State();
		const int StatusCode = m_pTranscribeRequest->StatusCode();
		json_value *pJson = (HttpState == EHttpState::DONE) ? m_pTranscribeRequest->ResultJson() : nullptr;
		m_pTranscribeRequest = nullptr;

		char aParsedText[MAX_CHAT_LENGTH] = {};
		char aErrorMsg[160] = {};

		if(pJson && pJson->type == json_object)
		{
			if(StatusCode == 200)
			{
				const json_value *pText = json_object_get(pJson, "text");
				if(pText && pText->type == json_string)
				{
					SanitizeTranscript(json_string_get(pText), aParsedText, sizeof(aParsedText));
				}
			}
			else
			{
				const json_value *pErr = json_object_get(pJson, "error");
				if(pErr && pErr->type == json_string)
				{
					SanitizeTranscript(json_string_get(pErr), aErrorMsg, sizeof(aErrorMsg));
				}
				else if(pErr && pErr->type == json_object)
				{
					const json_value *pErrMsg = json_object_get(pErr, "message");
					if(pErrMsg && pErrMsg->type == json_string)
						SanitizeTranscript(json_string_get(pErrMsg), aErrorMsg, sizeof(aErrorMsg));
				}
			}
			json_value_free(pJson);
		}
		else if(pJson)
		{
			json_value_free(pJson);
		}

		if(StatusCode == 200 && aParsedText[0] != '\0')
		{
			str_copy(m_aPendingText, aParsedText);
			m_PendingTeam = (g_Config.m_AcVoiceTextChannel == 0);
			GameClient()->m_Binds.GetKey("+ac_voice_text", m_aCachedBindKey, sizeof(m_aCachedBindKey));
			if(m_aCachedBindKey[0] == '\0')
				str_copy(m_aCachedBindKey, "bind");

			const int64_t Now = time_get();
			const int TimeoutSec = std::clamp((int)g_Config.m_AcVoiceTextConfirmTimeout, 3, 20);
			m_ConfirmStartTime = Now;
			m_ConfirmDeadline = Now + time_freq() * TimeoutSec;
			m_State = STATE_PENDING_CONFIRM;
			return;
		}

		m_State = STATE_IDLE;
		if(StatusCode == 200)
		{
			SetStatusBanner(TCLocalize("No se entendio el audio"), false, 3.0f);
		}
		else if(StatusCode == 429)
		{
			SetStatusBanner(TCLocalize("Limite temporal alcanzado, espera unos segundos"), true, 3.5f);
		}
		else if(aErrorMsg[0] != '\0')
		{
			SetStatusBanner(aErrorMsg, true, 3.5f);
		}
		else
		{
			SetStatusBanner(TCLocalize("Error de conexion con el servidor de voz"), true, 3.5f);
		}
		return;
	}

	if(m_State == STATE_PENDING_CONFIRM)
	{
		if(time_get() >= m_ConfirmDeadline)
		{
			m_aPendingText[0] = '\0';
			m_State = STATE_IDLE;
		}
	}
}

void CAClientVoiceText::OnRender()
{
	const int64_t Now = time_get();
	if(m_State == STATE_IDLE && Now >= m_StatusBannerUntil)
		return;
	if(Client()->State() != IClient::STATE_ONLINE)
		return;

#if defined(CONF_VIDEORECORDER)
	if(!((IVideo::Current() && g_Config.m_ClVideoShowhud) || (!IVideo::Current() && g_Config.m_ClShowhud)))
		return;
#else
	if(!g_Config.m_ClShowhud)
		return;
#endif

	const CScreenRect PrevScreen = Graphics()->GetScreen();
	const float HudHeight = 300.0f;
	const float HudWidth = HudHeight * Graphics()->ScreenAspect();
	Graphics()->MapScreenToSize(HudWidth, HudHeight);

	const int64_t Freq = std::max<int64_t>(1, time_freq());
	const float TitleFont = 5.2f;
	const float BodyFont = 5.8f;

	if(m_State == STATE_RECORDING)
	{
		const float ElapsedSec = std::clamp((float)(Now - m_RecordStartTime) / (float)Freq, 0.0f, (float)MAX_RECORD_SECONDS);
		const char *pChanLabel = (g_Config.m_AcVoiceTextChannel == 0) ? TCLocalize("Equipo") : TCLocalize("Todos");
		char aLabel[96];
		str_format(aLabel, sizeof(aLabel), "%s [%s] %.1fs", TCLocalize("Grabando"), pChanLabel, ElapsedSec);

		const float CardW = std::clamp(TextRender()->TextWidth(TitleFont, aLabel, -1, -1.0f) + 22.0f, 106.0f, 190.0f);
		const float CardH = 16.0f;
		const float X = (HudWidth - CardW) * 0.5f;
		const float Y = HudHeight - 54.0f;

		CUIRect Card(X, Y, CardW, CardH);
		Card.Draw(ColorRGBA(0.06f, 0.07f, 0.10f, 0.84f), IGraphics::CORNER_ALL, 3.0f);

		const float Pulse = 0.65f + 0.35f * std::sin(ElapsedSec * 9.0f);
		CUIRect Dot(X + 4.5f, Y + 4.3f, 3.4f, 3.4f);
		Dot.Draw(ColorRGBA(0.96f, 0.24f, 0.24f, Pulse), IGraphics::CORNER_ALL, 1.7f);

		CUIRect TextR(X + 10.5f, Y + 1.5f, CardW - 14.0f, 9.0f);
		TextRender()->TextColor(0.96f, 0.97f, 1.0f, 0.98f);
		Ui()->DoLabel(&TextR, aLabel, TitleFont, TEXTALIGN_ML);

		CUIRect MeterBg(X + 4.5f, Y + CardH - 3.2f, CardW - 9.0f, 1.6f);
		MeterBg.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.14f), IGraphics::CORNER_ALL, 0.8f);
		if(m_MicLevel > 0.01f)
		{
			CUIRect MeterFill = MeterBg;
			MeterFill.w = MeterBg.w * std::clamp(m_MicLevel, 0.0f, 1.0f);
			MeterFill.Draw(ColorRGBA(0.95f, 0.32f, 0.32f, 0.92f), IGraphics::CORNER_ALL, 0.8f);
		}
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}
	else if(m_State == STATE_TRANSCRIBING)
	{
		const char *pText = TCLocalize("Transcribiendo voz...");
		const float CardW = std::clamp(TextRender()->TextWidth(TitleFont, pText, -1, -1.0f) + 20.0f, 96.0f, 180.0f);
		const float CardH = 13.0f;
		const float X = (HudWidth - CardW) * 0.5f;
		const float Y = HudHeight - 52.0f;

		CUIRect Card(X, Y, CardW, CardH);
		Card.Draw(ColorRGBA(0.06f, 0.07f, 0.10f, 0.84f), IGraphics::CORNER_ALL, 3.0f);

		CUIRect Dot(X + 4.5f, Y + (CardH - 3.2f) * 0.5f, 3.2f, 3.2f);
		Dot.Draw(ColorRGBA(0.98f, 0.72f, 0.20f, 0.95f), IGraphics::CORNER_ALL, 1.6f);

		CUIRect TextR(X + 10.5f, Y, CardW - 14.0f, CardH);
		TextRender()->TextColor(0.96f, 0.97f, 1.0f, 0.98f);
		Ui()->DoLabel(&TextR, pText, TitleFont, TEXTALIGN_ML);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}
	else if(m_State == STATE_PENDING_CONFIRM)
	{
		const int RemainingSec = std::max(1, (int)((m_ConfirmDeadline - Now + Freq - 1) / Freq));
		const char *pChanTag = m_PendingTeam ? "EQUIPO" : "TODOS";
		char aHeader[128];
		str_format(aHeader, sizeof(aHeader), "[%s] Toca [%s] para enviar  |  %ds", pChanTag, m_aCachedBindKey, RemainingSec);

		char aQuoted[MAX_CHAT_LENGTH + 4];
		str_format(aQuoted, sizeof(aQuoted), "\"%s\"", m_aPendingText);

		const float HeaderW = TextRender()->TextWidth(4.5f, aHeader, -1, -1.0f);
		const float RawMsgW = TextRender()->TextWidth(BodyFont, aQuoted, -1, -1.0f);
		const float CardW = std::clamp(std::max(HeaderW, RawMsgW) + 14.0f, 132.0f, 236.0f);
		const float InnerW = CardW - 10.0f;

		float TextH = 0.0f;
		int LineCount = 1;
		STextSizeProperties SizeProps{};
		SizeProps.m_pHeight = &TextH;
		SizeProps.m_pLineCount = &LineCount;
		TextRender()->TextWidth(BodyFont, aQuoted, -1, InnerW, 0, SizeProps);
		const float MsgBoxH = std::max(8.5f, TextH + 1.5f);
		const float CardH = 12.0f + MsgBoxH + 3.5f;

		const float X = (HudWidth - CardW) * 0.5f;
		const float Y = HudHeight - 50.0f - CardH * 0.5f;

		CUIRect Card(X, Y, CardW, CardH);
		Card.Draw(ColorRGBA(0.05f, 0.07f, 0.10f, 0.88f), IGraphics::CORNER_ALL, 3.0f);

		CUIRect HeaderR(X + 5.0f, Y + 1.5f, InnerW, 7.5f);
		TextRender()->TextColor(m_PendingTeam ? ColorRGBA(0.35f, 0.92f, 0.55f, 0.98f) : ColorRGBA(0.40f, 0.78f, 1.0f, 0.98f));
		Ui()->DoLabel(&HeaderR, aHeader, 4.5f, TEXTALIGN_ML);

		CUIRect MsgR(X + 5.0f, Y + 9.5f, InnerW, MsgBoxH);
		SLabelProperties MsgProps;
		MsgProps.m_MaxWidth = InnerW;
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 1.0f);
		Ui()->DoLabel(&MsgR, aQuoted, BodyFont, TEXTALIGN_TL, MsgProps);

		const int64_t TotalTicks = std::max<int64_t>(1, m_ConfirmDeadline - m_ConfirmStartTime);
		const float Frac = std::clamp((float)(m_ConfirmDeadline - Now) / (float)TotalTicks, 0.0f, 1.0f);
		CUIRect BarBg(X + 4.5f, Y + CardH - 3.0f, CardW - 9.0f, 1.3f);
		BarBg.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.14f), IGraphics::CORNER_ALL, 0.65f);
		CUIRect BarFill = BarBg;
		BarFill.w = BarBg.w * Frac;
		BarFill.Draw(m_PendingTeam ? ColorRGBA(0.35f, 0.92f, 0.55f, 0.92f) : ColorRGBA(0.40f, 0.78f, 1.0f, 0.92f), IGraphics::CORNER_ALL, 0.65f);

		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}
	else if(Now < m_StatusBannerUntil && m_aStatusBanner[0] != '\0')
	{
		const float CardW = std::clamp(TextRender()->TextWidth(TitleFont, m_aStatusBanner, -1, -1.0f) + 14.0f, 76.0f, 220.0f);
		const float CardH = 12.0f;
		const float X = (HudWidth - CardW) * 0.5f;
		const float Y = HudHeight - 52.0f;

		CUIRect Card(X, Y, CardW, CardH);
		Card.Draw(m_StatusBannerError ? ColorRGBA(0.28f, 0.07f, 0.08f, 0.88f) : ColorRGBA(0.06f, 0.08f, 0.11f, 0.84f), IGraphics::CORNER_ALL, 3.0f);

		CUIRect TextR(X + 5.0f, Y, CardW - 10.0f, CardH);
		TextRender()->TextColor(m_StatusBannerError ? ColorRGBA(1.0f, 0.55f, 0.55f, 1.0f) : ColorRGBA(0.75f, 0.95f, 0.82f, 1.0f));
		Ui()->DoLabel(&TextR, m_aStatusBanner, TitleFont, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}

	Graphics()->MapScreen(PrevScreen);
}
