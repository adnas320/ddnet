#include "translator.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/console.h>
#include <engine/external/json-parser/json.h>
#include <engine/shared/config.h>

#include <game/client/gameclient.h>

#include <algorithm>

static const int MAX_ACTIVE = 3;
static const size_t MAX_QUEUE = 24;
static const size_t MAX_CACHE = 400;

static bool HasLetters(const char *pStr)
{
	const char *p = pStr;
	while(*p)
	{
		const int Code = str_utf8_decode(&p);
		if(Code > 0x40 && !(Code >= 0x5B && Code <= 0x60) && !(Code >= 0x7B && Code <= 0x7F))
			return true;
	}
	return false;
}

void CTranslator::OnConsoleInit()
{
	Console()->Register("tr_say", "s[lang] r[text]", CFGFLAG_CLIENT, ConTrSay, this, "Translate the text into the language (en, de, ru...) and send it to the chat");
}

void CTranslator::ConTrSay(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CTranslator *>(pUserData)->Translate(pResult->GetString(1), pResult->GetString(0), true, "", 0);
}

void CTranslator::OnReset()
{
	for(SJob &Job : m_vActive)
		if(Job.m_pRequest)
			Job.m_pRequest->Abort();
	m_vActive.clear();
	m_Queue.clear();
}

void CTranslator::RequestChat(int ClientId, const char *pText)
{
	if(!g_Config.m_ClTranslate || ClientId < 0 || ClientId >= MAX_CLIENTS)
		return;
	if(ClientId == GameClient()->m_Snap.m_LocalClientId && !g_Config.m_ClTranslateOwn)
		return;
	if(str_length(pText) < 2 || pText[0] == '/' || !HasLetters(pText))
		return;

	Translate(pText, g_Config.m_ClTranslateLang, false, GameClient()->m_aClients[ClientId].m_aName);
}

void CTranslator::Translate(const char *pText, const char *pTarget, bool Say, const char *pName, int Team)
{
	SJob Job;
	Job.m_Team = Team;
	Job.m_Text = pText;
	Job.m_Target = pTarget[0] ? pTarget : "ru";
	Job.m_Say = Say;
	Job.m_Name = pName;
	Job.m_Service = Usable(0, Client()->LocalTime()) ? 0 : m_Preferred;

	// the same text was already translated: show it at once
	const auto It = m_Cache.find(Job.m_Target + "|" + Job.m_Text);
	if(It != m_Cache.end())
	{
		Deliver(Job, It->second);
		return;
	}
	if(m_Queue.size() >= MAX_QUEUE)
		m_Queue.pop_front();
	m_Queue.push_back(std::move(Job));
}

namespace {
enum EKind
{
	KIND_GTX, // Google: [[["перевод","оригинал"],...],null,"язык"]
	KIND_CHROMEEX, // Google (расширение Chrome): {"sentences":[{"trans":..}],"src":"en"} или [["перевод","en"]]
	KIND_MYMEMORY,
	KIND_LINGVA, // {"translation":..}
	KIND_SIMPLY, // {"translated-text":..}
	KIND_LIBRE, // POST json -> {"translatedText":..}
	KIND_GEMINI, // Gemini API, нужен ключ
};
struct SService
{
	EKind m_Kind;
	const char *m_pHost;
};
// Много независимых сервисов: если один не отвечает, берётся следующий.
const SService gs_aServices[] = {
	{KIND_GEMINI, "generativelanguage.googleapis.com"},
	{KIND_GTX, "translate.googleapis.com"},
	{KIND_CHROMEEX, "clients5.google.com"},
	{KIND_GTX, "translate.google.com"},
	{KIND_GTX, "translate.google.com.ua"},
	{KIND_GTX, "translate.google.ru"},
	{KIND_MYMEMORY, "api.mymemory.translated.net"},
	{KIND_LINGVA, "lingva.ml"},
	{KIND_LINGVA, "lingva.thedaviddelta.com"},
	{KIND_LINGVA, "translate.plausibility.cloud"},
	{KIND_LINGVA, "lingva.garudalinux.org"},
	{KIND_LINGVA, "lingva.lunar.icu"},
	{KIND_SIMPLY, "simplytranslate.org"},
	{KIND_SIMPLY, "simplytranslate.pussthecat.org"},
	{KIND_SIMPLY, "st.tokhmi.xyz"},
	{KIND_LIBRE, "lt.vern.cc"},
	{KIND_LIBRE, "translate.terraprint.co"},
	{KIND_LIBRE, "libretranslate.de"},
};
} // namespace
static const int NUM_SERVICES_TOTAL = (int)(sizeof(gs_aServices) / sizeof(gs_aServices[0]));

// Gemini используется только если включён и есть ключ; после ошибки ненадолго пропускается (лимит, сеть)
bool CTranslator::Usable(int Index, float Now) const
{
	if(gs_aServices[Index % NUM_SERVICES_TOTAL].m_Kind != KIND_GEMINI)
		return true;
	return g_Config.m_ClTranslateGemini && g_Config.m_ClTranslateGeminiKey[0] != '\0' && Now >= m_GeminiSkipUntil;
}

static void JsonEscape(const char *pIn, char *pOut, size_t Size)
{
	size_t o = 0;
	for(; *pIn && o + 8 < Size; pIn++)
	{
		const unsigned char c = *pIn;
		if(c == '"' || c == '\\')
		{
			pOut[o++] = '\\';
			pOut[o++] = c;
		}
		else if(c == '\n' || c == '\r' || c == '\t')
			pOut[o++] = ' ';
		else if(c < 0x20)
			continue;
		else
			pOut[o++] = c;
	}
	pOut[o] = '\0';
}

void CTranslator::Start(SJob &Job)
{
	const SService &Service = gs_aServices[Job.m_Service % NUM_SERVICES_TOTAL];
	char aEscaped[2048];
	EscapeUrl(aEscaped, Job.m_Text.c_str());
	char aLang[32];
	EscapeUrl(aLang, Job.m_Target.c_str());
	char aUrl[2700];
	switch(Service.m_Kind)
	{
	case KIND_GTX:
		str_format(aUrl, sizeof(aUrl), "https://%s/translate_a/single?client=gtx&sl=auto&tl=%s&dt=t&q=%s", Service.m_pHost, aLang, aEscaped);
		break;
	case KIND_CHROMEEX:
		str_format(aUrl, sizeof(aUrl), "https://%s/translate_a/t?client=dict-chrome-ex&sl=auto&tl=%s&q=%s", Service.m_pHost, aLang, aEscaped);
		break;
	case KIND_MYMEMORY:
	{
		char aPair[64];
		str_format(aPair, sizeof(aPair), "Autodetect|%s", Job.m_Target.c_str());
		char aPairEscaped[128];
		EscapeUrl(aPairEscaped, aPair);
		str_format(aUrl, sizeof(aUrl), "https://%s/get?q=%s&langpair=%s", Service.m_pHost, aEscaped, aPairEscaped);
		break;
	}
	case KIND_LINGVA:
		str_format(aUrl, sizeof(aUrl), "https://%s/api/v1/auto/%s/%s", Service.m_pHost, aLang, aEscaped);
		break;
	case KIND_SIMPLY:
		str_format(aUrl, sizeof(aUrl), "https://%s/api/translate/?engine=google&from=auto&to=%s&text=%s", Service.m_pHost, aLang, aEscaped);
		break;
	case KIND_LIBRE:
		str_format(aUrl, sizeof(aUrl), "https://%s/translate", Service.m_pHost);
		break;
	case KIND_GEMINI:
		str_format(aUrl, sizeof(aUrl), "https://%s/v1beta/models/%s:generateContent", Service.m_pHost, g_Config.m_ClTranslateGeminiModel);
		break;
	}

	if(Service.m_Kind == KIND_GEMINI)
	{
		const char *pLang = Job.m_Target.c_str();
		const char *pLangName = pLang;
		if(str_comp_nocase_num(pLang, "ru", 2) == 0)
			pLangName = "Russian";
		else if(str_comp_nocase_num(pLang, "en", 2) == 0)
			pLangName = "English";
		else if(str_comp_nocase(pLang, "zh-CN") == 0 || str_comp_nocase(pLang, "zh") == 0)
			pLangName = "Simplified Chinese";
		char aText[2048];
		JsonEscape(Job.m_Text.c_str(), aText, sizeof(aText));
		char aJson[4600];
		str_format(aJson, sizeof(aJson),
			"{\"systemInstruction\":{\"parts\":[{\"text\":\"You are a professional translator for the in-game chat of DDNet/Teeworlds, a fast multiplayer platformer. "
			"Translate the user's chat message into %s. Rules: keep the exact meaning, tone and register; understand gamer slang and abbreviations "
			"(gg, wp, ez, afk, brb, lol, noob, rip, hf, gl, ty, np, hook, freeze, unfreeze, tele, shotgun, grenade, laser, tee, map names) and render them naturally in the target language, "
			"keep player names, map names, numbers, URLs and emoticons unchanged, never censor or soften swearing, never add explanations, quotes or notes. "
			"If the message is already in the target language, output it unchanged. Output ONLY the translation.\"}]},"
			"\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":\"%s\"}]}],"
			"\"generationConfig\":{\"temperature\":0.1,\"maxOutputTokens\":600},"
			"\"safetySettings\":[{\"category\":\"HARM_CATEGORY_HARASSMENT\",\"threshold\":\"BLOCK_NONE\"},{\"category\":\"HARM_CATEGORY_HATE_SPEECH\",\"threshold\":\"BLOCK_NONE\"},"
			"{\"category\":\"HARM_CATEGORY_SEXUALLY_EXPLICIT\",\"threshold\":\"BLOCK_NONE\"},{\"category\":\"HARM_CATEGORY_DANGEROUS_CONTENT\",\"threshold\":\"BLOCK_NONE\"}]}",
			pLangName, aText);
		Job.m_pRequest = HttpPostJson(aUrl, aJson);
		Job.m_pRequest->HeaderString("x-goog-api-key", g_Config.m_ClTranslateGeminiKey);
	}
	else if(Service.m_Kind == KIND_LIBRE)
	{
		char aText[2048];
		JsonEscape(Job.m_Text.c_str(), aText, sizeof(aText));
		char aJson[2400];
		str_format(aJson, sizeof(aJson), "{\"q\":\"%s\",\"source\":\"auto\",\"target\":\"%s\",\"format\":\"text\"}", aText, Job.m_Target.c_str());
		Job.m_pRequest = HttpPostJson(aUrl, aJson);
	}
	else
		Job.m_pRequest = HttpGet(aUrl);
	Job.m_pRequest->WriteToMemory();
	Job.m_pRequest->Timeout(CTimeout{4000, Service.m_Kind == KIND_GEMINI ? 9000 : 6000, 0, 0});
	Job.m_pRequest->MaxResponseSize(256 * 1024);
	Job.m_pRequest->LogProgress(HTTPLOG::NONE);
	Http()->Run(Job.m_pRequest);
}

bool CTranslator::Parse(SJob &Job, std::string &Result, std::string &Detected) const
{
	json_value *pRoot = Job.m_pRequest->ResultJson();
	if(!pRoot)
		return false;
	bool Ok = false;
	Result.clear();
	Detected.clear();
	switch(gs_aServices[Job.m_Service % NUM_SERVICES_TOTAL].m_Kind)
	{
	case KIND_GTX:
		if(pRoot->type == json_array && pRoot->u.array.length > 0 && (*pRoot)[0].type == json_array)
		{
			const json_value &Parts = (*pRoot)[0];
			for(unsigned i = 0; i < Parts.u.array.length; i++)
			{
				const json_value &Part = Parts[i];
				if(Part.type == json_array && Part.u.array.length > 0 && Part[0].type == json_string)
					Result += Part[0].u.string.ptr;
			}
			if(pRoot->u.array.length > 2 && (*pRoot)[2].type == json_string)
				Detected = (*pRoot)[2].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_CHROMEEX:
		if(pRoot->type == json_object)
		{
			const json_value &Sentences = (*pRoot)["sentences"];
			if(Sentences.type == json_array)
				for(unsigned i = 0; i < Sentences.u.array.length; i++)
					if(Sentences[i].type == json_object && Sentences[i]["trans"].type == json_string)
						Result += Sentences[i]["trans"].u.string.ptr;
			if((*pRoot)["src"].type == json_string)
				Detected = (*pRoot)["src"].u.string.ptr;
		}
		else if(pRoot->type == json_array && pRoot->u.array.length > 0)
		{
			const json_value &First = (*pRoot)[0];
			if(First.type == json_string)
				Result = First.u.string.ptr;
			else if(First.type == json_array && First.u.array.length > 0 && First[0].type == json_string)
			{
				Result = First[0].u.string.ptr;
				if(First.u.array.length > 1 && First[1].type == json_string)
					Detected = First[1].u.string.ptr;
			}
		}
		Ok = !Result.empty();
		break;
	case KIND_MYMEMORY:
		if(pRoot->type == json_object)
		{
			const json_value &Data = (*pRoot)["responseData"];
			if(Data.type == json_object && Data["translatedText"].type == json_string)
			{
				Result = Data["translatedText"].u.string.ptr;
				Ok = !Result.empty() && str_find_nocase(Result.c_str(), "MYMEMORY WARNING") == nullptr && str_find_nocase(Result.c_str(), "INVALID") == nullptr;
			}
		}
		break;
	case KIND_LINGVA:
		if(pRoot->type == json_object && (*pRoot)["translation"].type == json_string)
		{
			Result = (*pRoot)["translation"].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_SIMPLY:
		if(pRoot->type == json_object && (*pRoot)["translated-text"].type == json_string)
		{
			Result = (*pRoot)["translated-text"].u.string.ptr;
			if((*pRoot)["source_language"].type == json_string)
				Detected = (*pRoot)["source_language"].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_LIBRE:
		if(pRoot->type == json_object && (*pRoot)["translatedText"].type == json_string)
		{
			Result = (*pRoot)["translatedText"].u.string.ptr;
			Ok = !Result.empty();
		}
		break;
	case KIND_GEMINI:
		if(pRoot->type == json_object && (*pRoot)["candidates"].type == json_array && (*pRoot)["candidates"].u.array.length > 0)
		{
			const json_value &Content = (*pRoot)["candidates"][0]["content"];
			if(Content.type == json_object && Content["parts"].type == json_array)
				for(unsigned i = 0; i < Content["parts"].u.array.length; i++)
					if(Content["parts"][i].type == json_object && Content["parts"][i]["text"].type == json_string)
						Result += Content["parts"][i]["text"].u.string.ptr;
			// trim
			while(!Result.empty() && (Result.back() == '\n' || Result.back() == ' '))
				Result.pop_back();
			size_t Start = 0;
			while(Start < Result.size() && (Result[Start] == '\n' || Result[Start] == ' '))
				Start++;
			Result.erase(0, Start);
			Ok = !Result.empty();
		}
		break;
	}
	json_value_free(pRoot);
	return Ok;
}

void CTranslator::Deliver(const SJob &Job, const std::string &Result)
{
	if(Job.m_Say)
	{
		GameClient()->m_Chat.m_SkipTranslate = true;
		GameClient()->m_Chat.SendChat(Job.m_Team, Result.c_str());
		GameClient()->m_Chat.m_SkipTranslate = false;
		return;
	}
	char aBuf[1024];
	if(Job.m_Name.empty())
		str_format(aBuf, sizeof(aBuf), "[Перевод] %s", Result.c_str());
	else
		str_format(aBuf, sizeof(aBuf), "[Перевод] %s: %s", Job.m_Name.c_str(), Result.c_str());
	GameClient()->m_Chat.Echo(aBuf);
}

void CTranslator::OnRender()
{
	const float Now = Client()->LocalTime();

	for(size_t i = 0; i < m_vActive.size();)
	{
		SJob &Job = m_vActive[i];
		const EHttpState State = Job.m_pRequest->State();
		if(State == EHttpState::QUEUED || State == EHttpState::RUNNING)
		{
			i++;
			continue;
		}

		std::string Result, Detected;
		const bool Ok = State == EHttpState::DONE && Parse(Job, Result, Detected);
		if(Ok)
		{
			m_Failures = 0;
			if(gs_aServices[Job.m_Service % NUM_SERVICES_TOTAL].m_Kind != KIND_GEMINI)
				m_Preferred = Job.m_Service % NUM_SERVICES_TOTAL;
			if(m_Cache.size() >= MAX_CACHE)
				m_Cache.clear();
			m_Cache[Job.m_Target + "|" + Job.m_Text] = Result;
			const bool SameLanguage = !Detected.empty() && str_comp_nocase_num(Detected.c_str(), Job.m_Target.c_str(), 2) == 0;
			const bool SameText = str_comp_nocase(Result.c_str(), Job.m_Text.c_str()) == 0;
			if(Job.m_Say || (!SameLanguage && !SameText))
				Deliver(Job, Result);
			m_vActive.erase(m_vActive.begin() + i);
			continue;
		}

		// the service failed: try the next one, wait a bit more each time
		Job.m_pRequest = nullptr;
		if(gs_aServices[Job.m_Service % NUM_SERVICES_TOTAL].m_Kind == KIND_GEMINI)
			m_GeminiSkipUntil = Now + 45.0f;
		do
		{
			Job.m_Service = (Job.m_Service + 1) % NUM_SERVICES_TOTAL;
		} while(!Usable(Job.m_Service, Now));
		Job.m_Tried++;
		if(Job.m_Tried < NUM_SERVICES_TOTAL * 2)
		{
			m_Failures++;
			m_Queue.push_front(std::move(Job));
		}
		else if(Job.m_Say)
		{
			GameClient()->m_Chat.m_SkipTranslate = true;
			GameClient()->m_Chat.SendChat(Job.m_Team, Job.m_Text.c_str()); // do not lose the message
			GameClient()->m_Chat.m_SkipTranslate = false;
		}
		m_vActive.erase(m_vActive.begin() + i);
		m_NextStart = Now + std::min(0.05f * m_Failures, 0.5f);
	}

	while(!m_Queue.empty() && (int)m_vActive.size() < MAX_ACTIVE && Now >= m_NextStart)
	{
		SJob Job = std::move(m_Queue.front());
		m_Queue.pop_front();
		Start(Job);
		m_vActive.push_back(std::move(Job));
	}
}

bool CTranslator::SendTranslated(int Team, const char *pLine)
{
	if(!g_Config.m_ClTranslateSend || str_length(pLine) < 2 || pLine[0] == '/' || !HasLetters(pLine))
		return false;
	Translate(pLine, g_Config.m_ClTranslateSendLang, true, "", Team);
	return true;
}
